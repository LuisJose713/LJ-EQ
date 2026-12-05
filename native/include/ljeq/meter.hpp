#pragma once
#include <atomic>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <algorithm>
#include <ljeq/oversampled_peak.hpp>

namespace ljeq {
// One audio writer. Readers on the UI/control thread obtain a coherent snapshot
// or a busy indication; bounded reads never spin in the audio callback.
class Meter {
    static_assert(std::atomic<std::uint64_t>::is_always_lock_free);
    static_assert(std::atomic<float>::is_always_lock_free);
    std::atomic<std::uint64_t> sequence{0},frames{0},clip_blocks{0};
    std::array<std::atomic<float>,5> values{};
    std::atomic<float> min_gain{1},end_gain{1};
    std::uint64_t total=0,clips=0;
    OversampledPeak estimator;
    bool peak_enabled=false;
    std::atomic<std::uint32_t> peak_flags{0};
    std::atomic<float> reconstructed_l{0},reconstructed_r{0};
public:
    struct Snapshot { float peak_l,peak_r,rms_l,rms_r,correlation;std::uint64_t frames,clip_blocks; float min_gain,end_gain; std::uint32_t peak_flags;float reconstructed_l,reconstructed_r; };
    // Quiescent configuration; invalidate prior reconstructed values immediately.
    void configure_peak(bool enabled) noexcept {
        estimator.reset();peak_enabled=enabled;
        sequence.fetch_add(1);peak_flags.store(enabled?1u:0u);reconstructed_l.store(0);reconstructed_r.store(0);sequence.fetch_add(1);
    }
    // Per processed block, post-DSP. Clipping flag comes from the DSP before saturation.
    void publish(const float* pcm,std::size_t n,std::size_t channels,bool clipped,float minimum=1.f,float ending=1.f) noexcept {
        if(!pcm||!n||(channels!=1&&channels!=2))return;
        double ll=0,rr=0,lr=0,pl=0,pr=0;
        for(std::size_t i=0;i<n;++i){double l=pcm[i*channels],r=channels==2?pcm[i*channels+1]:l;if(!std::isfinite(l))l=0;if(!std::isfinite(r))r=0;
            pl=std::max(pl,std::abs(l));pr=std::max(pr,std::abs(r));ll+=l*l;rr+=r*r;lr+=l*r;}
        total+=n;if(clipped)++clips;
        const float corr=ll>0&&rr>0?static_cast<float>(std::clamp(lr/std::sqrt(ll*rr),-1.,1.)):0.f;
        const float v[]={static_cast<float>(pl),static_cast<float>(pr),static_cast<float>(std::sqrt(ll/n)),static_cast<float>(std::sqrt(rr/n)),corr};
        OversampledPeak::Peaks peaks{};
        if(peak_enabled)estimator.measure({pcm,n*channels},n,static_cast<unsigned>(channels),peaks);
        // Sequentially consistent atomics ensure readers cannot observe values from a later publication with an earlier sequence.
        sequence.fetch_add(1);
        for(std::size_t i=0;i<5;++i)values[i].store(v[i]);
        min_gain.store(minimum);end_gain.store(ending);
        peak_flags.store(peak_enabled?3u:0u);reconstructed_l.store(static_cast<float>(peaks.left));reconstructed_r.store(static_cast<float>(peaks.right));
        frames.store(total);clip_blocks.store(clips);sequence.fetch_add(1);
    }
    bool snapshot(Snapshot& out) const noexcept {
        for(int attempt=0;attempt<3;++attempt){const auto before=sequence.load();if(before&1u)continue;
            Snapshot s{values[0].load(),values[1].load(),values[2].load(),values[3].load(),values[4].load(),frames.load(),clip_blocks.load(),min_gain.load(),end_gain.load(),peak_flags.load(),reconstructed_l.load(),reconstructed_r.load()};
            if(before==sequence.load()){out=s;return true;}}
        return false;
    }
};
}
