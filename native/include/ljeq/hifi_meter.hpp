#pragma once
#include <array>
#include <atomic>
#include <algorithm>
#include <cmath>
#include <cstdint>
namespace ljeq::hifi {
struct MeterReading {
    std::array<float,6> peak{},rms{}; // physical output slot order
    float limiter_gain=1;
    unsigned outputs=0;
    std::uint64_t frames=0;
};
// Single audio writer; block publication, bounded reader retry. No locks.
class OutputMeter {
    static_assert(std::atomic<float>::is_always_lock_free);
    static_assert(std::atomic<unsigned>::is_always_lock_free);
    static_assert(std::atomic<std::uint64_t>::is_always_lock_free);
    std::atomic<std::uint64_t> sequence{0},frames{0};
    std::atomic<unsigned> outputs{0};
    std::atomic<float> reduction{1};
    std::array<std::atomic<float>,6> peaks{},rms{};
public:
    void publish(const MeterReading& m)noexcept{
        sequence.fetch_add(1);
        for(unsigned i=0;i<6;++i){peaks[i].store(m.peak[i]);rms[i].store(m.rms[i]);}
        reduction.store(m.limiter_gain);outputs.store(m.outputs);frames.store(m.frames);
        sequence.fetch_add(1);
    }
    bool read(MeterReading& out)const noexcept{
        for(unsigned attempt=0;attempt<3;++attempt){
            const auto begin=sequence.load();if(begin&1)continue;
            MeterReading m{};
            for(unsigned i=0;i<6;++i){m.peak[i]=peaks[i].load();m.rms[i]=rms[i].load();}
            m.limiter_gain=reduction.load();m.outputs=outputs.load();m.frames=frames.load();
            if(begin==sequence.load()){out=m;return m.frames!=0;}
        }
        return false;
    }
};
}
