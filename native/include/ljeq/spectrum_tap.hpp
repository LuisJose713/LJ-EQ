#pragma once
#include <ljeq/spectrum.hpp>
#include <atomic>
#include <cstdint>
namespace ljeq {
// Single audio producer and single analysis consumer. Configure/destruct only
// when both are quiescent. Drop newest on overflow, never wait in producer.
class SpectrumTap {
public:
    static constexpr std::size_t capacity=32768;
    struct Result {Spectrum::Frame spectrum;std::uint64_t end_frame=0,dropped=0,gaps=0;};
private:
    struct Sample {float l,r;std::uint64_t sequence;};
    static_assert(std::atomic<std::uint64_t>::is_always_lock_free);
    std::array<Sample,capacity> ring{};
    alignas(64) std::atomic<std::uint64_t> write{0},dropped{0};
    alignas(64) std::atomic<std::uint64_t> read{0};
    std::uint64_t source=0,expected=0,gaps=0;
    unsigned n=0,channels=0,filled=0;
    Spectrum fft;
    std::array<float,Spectrum::max_size*2> window{},latest_window{};
public:
    bool configure(unsigned rate,unsigned size,unsigned ch) noexcept {
        if((ch!=1&&ch!=2)||!fft.configure(rate,size))return false;
        n=size;channels=ch;filled=0;source=expected=gaps=0;
        write.store(0);read.store(0);dropped.store(0);return true;
    }
    // Producer only: advance the source clock without queuing PCM.
    // The consumer detects the gap and resets analysis after resuming.
    void skip(unsigned frames) noexcept {source+=frames;}
    bool push(std::span<const float> pcm,unsigned frames) noexcept {
        if(!channels||frames>8192||frames>pcm.size()/channels)return false;
        const auto w=write.load(std::memory_order_relaxed),r=read.load(std::memory_order_acquire);
        const auto count=std::min<std::uint64_t>(frames,capacity-(w-r));
        for(std::uint64_t i=0;i<count;++i){const auto l=pcm[i*channels];ring[(w+i)&(capacity-1)]={l,channels==2?pcm[i*2+1]:l,source+i};}
        source+=frames;dropped.fetch_add(frames-count,std::memory_order_relaxed);
        write.store(w+count,std::memory_order_release);return true;
    }
    // Same single consumer as poll(). Release one queue snapshot without
    // evaluating an FFT. Never splice a partial window across a hidden view.
    // Count actual producer overruns separately from intentionally skipped PCM.
    bool discard_pending() noexcept {
        if(!channels)return false;
        const auto r=read.load(std::memory_order_relaxed),w=write.load(std::memory_order_acquire);
        if(r!=w){
            const auto end=ring[(w-1)&(capacity-1)].sequence+1;
            if(end-expected!=w-r)++gaps;
            expected=end;
            read.store(w,std::memory_order_release);
        }
        filled=0;
        return true;
    }
    // Worker only. At most capacity frames scanned and one FFT per call.
    // Discard partial windows at a discontinuity. BUSY leaves output intact.
    bool poll(Result& out) noexcept {
        if(!channels)return false;
        auto r=read.load(std::memory_order_relaxed);const auto w=write.load(std::memory_order_acquire);
        while(r!=w){const auto v=ring[r&(capacity-1)];++r;
            if(v.sequence!=expected){filled=0;++gaps;}
            expected=v.sequence+1;window[filled*channels]=v.l;if(channels==2)window[filled*2+1]=v.r;
            if(++filled==n){filled=0;read.store(r,std::memory_order_release);
                fft.analyze({window.data(),std::size_t(n)*channels},channels,out.spectrum);
                out.end_frame=expected;out.dropped=dropped.load(std::memory_order_relaxed);out.gaps=gaps;return true;}
        }
        read.store(r,std::memory_order_release);return false;
    }
    // Display-only consumer: scan one bounded queue snapshot, but transform
    // only its newest complete contiguous window. Retain any trailing partial
    // window. A discontinuity invalidates earlier candidates in this poll.
    // Deliberately skipped display windows do not count as lost PCM.
    bool poll_latest(Result& out) noexcept {
        if(!channels)return false;
        auto r=read.load(std::memory_order_relaxed);
        const auto w=write.load(std::memory_order_acquire);
        const auto count=std::size_t(n)*channels;
        std::uint64_t end=0;
        while(r!=w){
            const auto v=ring[r&(capacity-1)];++r;
            if(v.sequence!=expected){filled=0;++gaps;end=0;}
            expected=v.sequence+1;
            window[filled*channels]=v.l;
            if(channels==2)window[filled*2+1]=v.r;
            if(++filled==n){
                filled=0;std::copy_n(window.data(),count,latest_window.data());end=expected;
            }
        }
        read.store(r,std::memory_order_release);
        if(!end)return false;
        if(!fft.analyze({latest_window.data(),count},channels,out.spectrum))return false;
        out.end_frame=end;out.dropped=dropped.load(std::memory_order_relaxed);out.gaps=gaps;return true;
    }
};
}
