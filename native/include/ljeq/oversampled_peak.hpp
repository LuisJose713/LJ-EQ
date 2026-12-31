#pragma once
#include <array>
#include <algorithm>
#include <cmath>
#include <cstddef>
#include <numbers>
#include <span>
#if defined(_M_X64) || defined(__SSE2__)
#include <emmintrin.h>
#endif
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
    std::array<std::array<double,2>,taps*2> history{};
    std::size_t head=0,tail=0;
public:
    static constexpr unsigned delay_frames=16;
    struct Peaks {double left=0,right=0;};
    void reset() noexcept {history={};head=tail=0;}
    // Includes immediate sample peaks as a lower bound. Interpolated phases
    // describe an interval about 16 frames earlier; retain state across blocks.
    // Feed 16 zero frames offline to cover the last original interval;
    // 32 zero frames cover the complete FIR tail.
    bool measure(std::span<const float> input,std::size_t frames,unsigned channels,Peaks& out) noexcept {
        if((channels!=1&&channels!=2)||frames>input.size()/channels)return false;
        Peaks p{};
        for(std::size_t i=0;i<frames;++i){
            head=(head+taps-1)&(taps-1);
            const auto clean=[](float x) noexcept {return std::isfinite(x)?double(x):0.;};
            const double l=clean(input[i*channels]),r=channels==2?clean(input[2*i+1]):0.;
            history[head]=history[head+taps]={l,r};
            // The complete impulse response must drain before skipping silence.
            if(l!=0||r!=0)tail=taps;
            if(!tail)continue;
            --tail;
            p.left=std::max(p.left,std::abs(l));p.right=std::max(p.right,std::abs(r));
#if defined(_M_X64) || defined(__SSE2__)
            if(channels==2){
                // One lane per channel, in the original summation order. Reuse
                // the same history load for the three interpolation phases.
                auto a=_mm_setzero_pd(),b=_mm_setzero_pd(),c=_mm_setzero_pd();
                for(std::size_t k=0;k<taps;++k){
                    const auto x=_mm_loadu_pd(history[head+k].data());
                    a=_mm_add_pd(a,_mm_mul_pd(x,_mm_set1_pd(kernel[0][k])));
                    b=_mm_add_pd(b,_mm_mul_pd(x,_mm_set1_pd(kernel[1][k])));
                    c=_mm_add_pd(c,_mm_mul_pd(x,_mm_set1_pd(kernel[2][k])));
                }
                const auto sign=_mm_set1_pd(-0.);
                const auto peak=_mm_max_pd(_mm_andnot_pd(sign,a),
                    _mm_max_pd(_mm_andnot_pd(sign,b),_mm_andnot_pd(sign,c)));
                p.left=std::max(p.left,_mm_cvtsd_f64(peak));
                p.right=std::max(p.right,_mm_cvtsd_f64(_mm_unpackhi_pd(peak,peak)));
                continue;
            }
#endif
            for(unsigned ch=0;ch<channels;++ch){
                double a=0,b=0,c=0;
                for(std::size_t k=0;k<taps;++k){
                    const double x=history[head+k][ch];
                    a+=kernel[0][k]*x;b+=kernel[1][k]*x;c+=kernel[2][k]*x;
                }
                auto& peak=ch?p.right:p.left;
                peak=std::max({peak,std::abs(a),std::abs(b),std::abs(c)});
            }
        }
        if(channels==1)p.right=p.left;
        out=p;return true;
    }
};
}
