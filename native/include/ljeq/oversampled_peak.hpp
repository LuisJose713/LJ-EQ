#pragma once
#include <array>
#include <algorithm>
#include <cmath>
#include <cstddef>
#include <numbers>
#include <span>
namespace ljeq {
// Experimental 4x intersample-peak estimator, not BS.1770-certified.
// Construct/reset outside callback; one streaming owner, fixed channel count
// until reset. No changes to PCM.
inline constexpr std::size_t interpolation_taps=32;
using InterpolationKernel=std::array<std::array<double,interpolation_taps>,3>;
inline InterpolationKernel interpolation_kernel() noexcept {
    InterpolationKernel kernel{};
    for(std::size_t phase=0;phase<3;++phase){
        double sum=0;
        for(std::size_t k=0;k<interpolation_taps;++k){
            const double x=double(k)-16.+double(phase+1)/4.;
            const double a=std::numbers::pi*x;
            const double w=.42+.5*std::cos(a/16.)+.08*std::cos(a/8.);
            kernel[phase][k]=(std::abs(a)<1e-12?1.:std::sin(a)/a)*w;sum+=kernel[phase][k];
        }
        for(auto& v:kernel[phase])v/=sum;
    }
    return kernel;
}
class OversampledPeak {
    static constexpr std::size_t taps=interpolation_taps;
    InterpolationKernel kernel=interpolation_kernel();
    std::array<std::array<double,taps*2>,2> history{};
    std::size_t head=0;
public:
    static constexpr unsigned delay_frames=16;
    struct Peaks {double left=0,right=0;};
    void reset() noexcept {history={};head=0;}
    // Includes immediate sample peaks as a lower bound. Interpolated phases
    // describe an interval about 16 frames earlier; retain state across blocks.
    // Feed 16 zero frames offline to cover the last original interval;
    // 32 zero frames cover the complete FIR tail.
    bool measure(std::span<const float> input,std::size_t frames,unsigned channels,Peaks& out) noexcept {
        if((channels!=1&&channels!=2)||frames>input.size()/channels)return false;
        Peaks p{};
        for(std::size_t i=0;i<frames;++i){
            head=(head+taps-1)&(taps-1);
            for(unsigned c=0;c<channels;++c){
                const double raw=input[i*channels+c];const double v=std::isfinite(raw)?raw:0.;
                auto& h=history[c];h[head]=h[head+taps]=v;
                double peak=std::abs(v);
                for(const auto& weights:kernel){double sum=0;for(std::size_t k=0;k<taps;++k)sum+=weights[k]*h[head+k];peak=std::max(peak,std::abs(sum));}
                auto& dest=c?p.right:p.left;dest=std::max(dest,peak);
            }
        }
        if(channels==1)p.right=p.left;
        out=p;return true;
    }
};
}
