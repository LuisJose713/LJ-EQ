#pragma once
#include <ljeq/direct_effect.hpp>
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
    std::jthread thread;
    void run(std::stop_token stop,DirectEffect& effect,bool spectrum,bool loudness) {
        ljeq_spectrum_v1 fft{};ljeq_loudness_v1 loud{};
        while(!stop.stop_requested()){
            // Bound FFT work per iteration so loudness cannot starve.
            if(spectrum)for(unsigned i=0;i<8&&!stop.stop_requested();++i){
                auto rc=effect.spectrum_poll(fft);if(rc==LJEQ_BUSY)break;
                {std::lock_guard guard(mutex);latest.spectrum_status=rc;if(rc==LJEQ_OK){latest.spectrum=fft;++latest.spectra;}}
                if(rc!=LJEQ_OK)break;
            }
            if(loudness&&!stop.stop_requested()){
                auto rc=effect.loudness_poll(loud);if(rc!=LJEQ_BUSY){std::lock_guard guard(mutex);latest.loudness_status=rc;if(rc==LJEQ_OK){latest.loudness=loud;++latest.loudness_updates;}}
            }
            std::this_thread::sleep_for(std::chrono::milliseconds(2));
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
        try {thread=std::jthread([this,&effect,spectrum,loudness](std::stop_token stop){run(stop,effect,spectrum,loudness);});}
        catch(const std::system_error&){return false;}
        return true;
    }
    void stop(){if(thread.joinable()){thread.request_stop();thread.join();}}
    Snapshot snapshot() const {std::lock_guard guard(mutex);return latest;}
};
}
