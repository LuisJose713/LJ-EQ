#pragma once
#include <ljeq/oversampled_peak.hpp>
namespace ljeq {
// Conservative intersample protection for the same finite 4x reconstruction
// kernel used by OversampledPeak. Not an IEC/BS.1770 certification, and not a
// transparent mastering limiter. The triangle bound deliberately trades level
// for safety. Fixed memory, bounded work, no allocation in process().
class IntersampleGuard {
    static constexpr std::size_t taps=interpolation_taps;
    InterpolationKernel weights=interpolation_kernel();
    std::array<std::array<double,taps*2>,2> history{};
    std::array<double,taps> limits{};
    std::size_t head=0;
    double ceiling=1,release=0,gain=1;
public:
    static constexpr std::size_t delay_frames=taps-1;
    IntersampleGuard() noexcept {for(auto& phase:weights)for(auto& w:phase)w=std::abs(w);reset();}
    void reset() noexcept {history={};limits.fill(1.);head=0;gain=1;}
    bool configure(double rate,double ceiling_db,double release_ms) noexcept {
        if(!std::isfinite(rate)||rate<44100||rate>192000||!std::isfinite(ceiling_db)||ceiling_db< -12||ceiling_db>0||!std::isfinite(release_ms)||release_ms<10||release_ms>1000)return false;
        // Margin for float PCM conversion and floating-point roundoff.
        ceiling=std::pow(10.,ceiling_db/20.)*(1.-1e-6);
        release=-std::expm1(-1./(rate*release_ms*.001));reset();return true;
    }
    double current_gain()const noexcept{return gain;}
    void process(double& left,double& right) noexcept {
        if(!std::isfinite(left))left=0;if(!std::isfinite(right))right=0;
        head=(head+taps-1)&(taps-1);
        history[0][head]=history[0][head+taps]=left;
        history[1][head]=history[1][head+taps]=right;
        double bound=std::max(std::abs(left),std::abs(right));
        for(const auto& w:weights){
            double l=0,r=0;
            for(std::size_t k=0;k<taps;++k){l+=w[k]*std::abs(history[0][head+k]);r+=w[k]*std::abs(history[1][head+k]);}
            bound=std::max({bound,l,r});
        }
        limits[head]=bound>ceiling?ceiling/bound:1.;
        // At n, output n-(taps-1). Every reconstruction window containing that
        // sample has now been observed. Every member gets a gain <= that
        // window's target, so the reconstructed output is bounded by ceiling.
        const auto target=*std::min_element(limits.begin(),limits.end());
        gain=std::min(target,gain+(1.-gain)*release);
        const auto delayed=head+taps-1;
        left=history[0][delayed]*gain;right=history[1][delayed]*gain;
    }
};
}
