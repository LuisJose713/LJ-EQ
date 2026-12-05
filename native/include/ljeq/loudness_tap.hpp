#pragma once
#include <ljeq/loudness.hpp>
#include <atomic>
#include <cstdint>
namespace ljeq {
// One producer, one analysis worker. Quiesce both for configuration/destruction.
// Drop newest analysis samples; never block or change audio. Any loss invalidates
// session-wide readings until reconfiguration; local windows restart at gaps.
class LoudnessTap {
public:
    static constexpr std::size_t capacity=32768;
    struct Result {
        Loudness::Reading local;
        IntegratedGate::Reading integrated;
        LoudnessRange::Reading range;
        uint64_t end_frame=0,dropped=0,gaps=0;
    };
private:
    struct Sample {float l,r;uint64_t seq;};
    static_assert(std::atomic<uint64_t>::is_always_lock_free);
    std::array<Sample,capacity> ring{};
    alignas(64) std::atomic<uint64_t> write{0},dropped{0};
    alignas(64) std::atomic<uint64_t> read{0};
    uint64_t source=0,expected=0,gaps=0,last_dropped=0;
    unsigned channels=0;
    Loudness meter;
public:
    bool configure(unsigned rate,unsigned ch) noexcept {
        if(!meter.configure(rate,ch))return false;
        channels=ch;source=expected=gaps=last_dropped=0;
        write.store(0);read.store(0);dropped.store(0);return true;
    }
    bool push(std::span<const float> pcm,unsigned frames) noexcept {
        if(!channels||frames>8192||frames>pcm.size()/channels)return false;
        const auto w=write.load(std::memory_order_relaxed),r=read.load(std::memory_order_acquire);
        const auto n=std::min<uint64_t>(frames,capacity-(w-r));
        for(uint64_t i=0;i<n;++i){const float l=pcm[i*channels];ring[(w+i)&(capacity-1)]={l,channels==2?pcm[i*2+1]:l,source+i};}
        source+=frames;dropped.fetch_add(frames-n,std::memory_order_relaxed);
        write.store(w+n,std::memory_order_release);return true;
    }
    // Bounded drain of one queue snapshot. No FFT/gating/sorting on producer.
    bool poll(Result& out) noexcept {
        if(!channels)return false;
        auto r=read.load(std::memory_order_relaxed);const auto w=write.load(std::memory_order_acquire);
        const auto losses=dropped.load(std::memory_order_relaxed);
        if(r==w&&losses==last_dropped)return false;
        while(r!=w){const auto v=ring[r&(capacity-1)];++r;
            if(v.seq!=expected){meter.reset();++gaps;}
            expected=v.seq+1;const float pcm[]={v.l,v.r};meter.push({pcm,channels});
        }
        read.store(r,std::memory_order_release);
        Result s{};s.local=meter.read();s.integrated=meter.read_integrated();s.range=meter.read_range();
        s.end_frame=expected;s.dropped=dropped.load(std::memory_order_relaxed);s.gaps=gaps;last_dropped=s.dropped;
        if(s.dropped){s.integrated.ready=false;s.integrated.lufs=-std::numeric_limits<double>::infinity();s.range.ready=s.range.stable=false;s.range.low=s.range.high=-std::numeric_limits<double>::infinity();s.range.range=0;}
        out=s;return true;
    }
};
}
