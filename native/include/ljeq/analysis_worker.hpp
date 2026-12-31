#pragma once
#include <ljeq/direct_effect.hpp>
#include <atomic>
#include <algorithm>
#include <chrono>
#include <mutex>
#include <thread>
namespace ljeq {
// Host-owned worker. One lifecycle owner; stop/join before effect reset,
// reconfiguration or destruction. Effect must outlive worker. Do not call
// start/stop/snapshot from audio callback. This is the sole poll consumer.
class AnalysisWorker {
public:
    struct Snapshot {
        ljeq_spectrum_v1 spectrum{};
        ljeq_loudness_v1 loudness{};
        int32_t spectrum_status=LJEQ_BUSY,loudness_status=LJEQ_BUSY;
        uint64_t spectra=0,loudness_updates=0;
    };
private:
    mutable std::mutex mutex;
    Snapshot latest{};
    std::thread thread;
    std::atomic<bool> stopping{false};
    void run(DirectEffect& effect,bool spectrum,bool loudness) {
        Snapshot current{};
        ljeq_spectrum_v1 fft{};ljeq_loudness_v1 loud{};
        unsigned idle_ms=2;
        while(!stopping.load(std::memory_order_relaxed)){
            bool changed=false;
            // Bound FFT work per iteration so loudness cannot starve.
            if(spectrum)for(unsigned i=0;i<8&&!stopping.load(std::memory_order_relaxed);++i){
                auto rc=effect.spectrum_poll(fft);if(rc==LJEQ_BUSY)break;
                current.spectrum_status=rc;changed=true;
                if(rc==LJEQ_OK){current.spectrum=fft;++current.spectra;}
                if(rc!=LJEQ_OK)break;
            }
            if(loudness&&!stopping.load(std::memory_order_relaxed)){
                auto rc=effect.loudness_poll(loud);
                if(rc!=LJEQ_BUSY){current.loudness_status=rc;changed=true;if(rc==LJEQ_OK){current.loudness=loud;++current.loudness_updates;}}
            }
            // Publish one coherent snapshot per iteration, not one lock per
            // FFT. Counts and last measurements remain exact; the audio producer
            // never touches this mutex. Publish a final partial batch on stop.
            if(changed){std::lock_guard guard(mutex);latest=current;}
            // Back off when both queues are empty. The 32k-frame spectrum
            // queue holds over 170 ms even at the highest supported rate.
            idle_ms=changed?2:std::min(10u,idle_ms+2);
            if(!stopping.load(std::memory_order_relaxed))std::this_thread::sleep_for(std::chrono::milliseconds(idle_ms));
        }
    }
public:
    AnalysisWorker()=default;
    AnalysisWorker(const AnalysisWorker&)=delete;
    AnalysisWorker& operator=(const AnalysisWorker&)=delete;
    ~AnalysisWorker(){stop();}
    bool start(DirectEffect& effect,bool spectrum,bool loudness) {
        if(thread.joinable()||(!spectrum&&!loudness))return false;
        {std::lock_guard guard(mutex);latest={};}
        stopping.store(false,std::memory_order_relaxed);
        try {thread=std::thread([this,&effect,spectrum,loudness]{run(effect,spectrum,loudness);});}
        catch(const std::system_error&){return false;}
        return true;
    }
    void stop(){if(thread.joinable()){stopping.store(true,std::memory_order_relaxed);thread.join();}}
    Snapshot snapshot() const {std::lock_guard guard(mutex);return latest;}
};
}
