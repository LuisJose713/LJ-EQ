#pragma once
#include <ljeq/loudness.hpp>
#include <ljeq/oversampled_peak.hpp>
#include <atomic>
#include <cstdint>
namespace ljeq::macos {
// One audio producer, one analysis consumer. All expensive analysis stays
// off the audio callback. Discontinuities invalidate session-wide values.
class OutputMetrics {
    static constexpr unsigned capacity=32768;
    struct Sample{float l,r;uint64_t seq;};
    std::array<Sample,capacity> ring{};
    alignas(64) std::atomic<uint64_t> write{0},dropped{0};
    alignas(64) std::atomic<uint64_t> read{0};
    static_assert(std::atomic<uint64_t>::is_always_lock_free);
    uint64_t source=0,expected=0,gaps=0,last_loss=0;
    Loudness loud;
    OversampledPeak peak;
    double max_l=0,max_r=0;
    bool configured=false;
public:
    struct Reading{
        uint64_t end_frame=0,dropped=0,gaps=0;
        uint32_t flags=0; // 1 M, 2 S, 4 I, 8 peak, 16 loss, 32 overflow, 64 segment
        double momentary=0,short_term=0,integrated=0,peak_l=0,peak_r=0;
    };
    bool configure(unsigned rate)noexcept{
        // Quiescent-only configuration. A failed reconfiguration must not
        // retain the previous clock as an apparently valid measurement.
        configured=false;
        if(!loud.configure(rate,2))return false;
        peak.reset();max_l=max_r=0;source=expected=gaps=last_loss=0;
        write.store(0);read.store(0);dropped.store(0);configured=true;return true;
    }
    // Producer only: advance the source clock without queuing PCM.
    // The consumer detects the gap and resets analysis after resuming.
    void skip(unsigned frames) noexcept {source+=frames;}
    bool push(std::span<const float> pcm,unsigned frames)noexcept{
        if(!configured||frames>8192||frames>pcm.size()/2)return false;
        const auto w=write.load(std::memory_order_relaxed),r=read.load(std::memory_order_acquire);
        const auto n=std::min<uint64_t>(frames,capacity-(w-r));
        for(uint64_t i=0;i<n;++i)ring[(w+i)&(capacity-1)]={pcm[i*2],pcm[i*2+1],source+i};
        source+=frames;dropped.fetch_add(frames-n,std::memory_order_relaxed);
        write.store(w+n,std::memory_order_release);return true;
    }
    bool poll(Reading& out)noexcept{
        if(!configured)return false;
        auto r=read.load(std::memory_order_relaxed);
        const auto w=write.load(std::memory_order_acquire);
        if(r==w&&dropped.load()==last_loss)return false;
        // Bound the work to one queue snapshot. Preserve filter history across
        // contiguous chunks; reset at any observed discontinuity.
        std::array<float,1024> chunk{};unsigned filled=0;
        auto flush=[&](){
            if(!filled)return;
            auto pcm=std::span<const float>(chunk.data(),filled*2);
            loud.push(pcm);OversampledPeak::Peaks p{};peak.measure(pcm,filled,2,p);
            max_l=std::max(max_l,p.left);max_r=std::max(max_r,p.right);filled=0;
        };
        while(r!=w){
            const auto s=ring[r&(capacity-1)];++r;
            if(s.seq!=expected){flush();loud.reset();peak.reset();max_l=max_r=0;++gaps;}
            expected=s.seq+1;chunk[filled*2]=s.l;chunk[filled*2+1]=s.r;
            if(++filled==512)flush();
        }
        flush();read.store(r,std::memory_order_release);
        const auto local=loud.read();const auto integrated=loud.read_integrated();
        Reading next{};next.end_frame=expected;next.dropped=dropped.load(std::memory_order_relaxed);next.gaps=gaps;last_loss=next.dropped;
        const auto db=[](double x){return x>0?20*std::log10(x):-std::numeric_limits<double>::infinity();};
        next.momentary=local.momentary;next.short_term=local.short_term;next.integrated=integrated.lufs;
        next.peak_l=db(max_l);next.peak_r=db(max_r);
        next.flags=(local.momentary_ready?1u:0u)|(local.short_ready?2u:0u)|
            (integrated.ready&&!next.dropped?4u:0u)|(expected&&!next.dropped?8u:0u)|
            (next.dropped?16u:0u)|(integrated.overflow?32u:0u)|(next.gaps?64u:0u);
        out=next;return true;
    }
};
}
