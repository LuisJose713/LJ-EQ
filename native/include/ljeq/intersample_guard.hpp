#pragma once
#include <ljeq/oversampled_peak.hpp>
namespace ljeq {
// Conservative intersample protection for the same finite 4x reconstruction
// kernel used by OversampledPeak. Not an IEC/BS.1770 certification.
// Fixed memory, bounded work, no allocation in process().
class IntersampleGuard {
    static constexpr std::size_t taps=interpolation_taps;
    InterpolationKernel weights=interpolation_kernel();
    std::array<std::array<double,2>,taps*2> history{};
    std::array<double,taps> limits{};
    std::size_t head=0,tail=0,pending=0;
    double ceiling=1,release=0,gain=1,quiet=0,margin=0,deep_scale=1;
    // Max absolute signed partial reconstruction, oldest to newest. The
    // last prefix is the actual 4x estimate. Earlier prefixes protect
    // against an abrupt gain reduction anywhere in this same FIR window.
    double peak_bound() const noexcept {
#if defined(_M_X64) || defined(__SSE2__)
        const auto sign=_mm_set1_pd(-0.);
        auto a=_mm_setzero_pd(),b=a,c=a,ma=a,mb=a,mc=a;
        for(std::size_t k=taps;k-->0;){
            const auto x=_mm_loadu_pd(history[head+k].data());
            a=_mm_add_pd(a,_mm_mul_pd(x,_mm_set1_pd(weights[0][k])));
            b=_mm_add_pd(b,_mm_mul_pd(x,_mm_set1_pd(weights[1][k])));
            c=_mm_add_pd(c,_mm_mul_pd(x,_mm_set1_pd(weights[2][k])));
            ma=_mm_max_pd(ma,_mm_andnot_pd(sign,a));
            mb=_mm_max_pd(mb,_mm_andnot_pd(sign,b));
            mc=_mm_max_pd(mc,_mm_andnot_pd(sign,c));
        }
        const auto peak=_mm_max_pd(ma,_mm_max_pd(mb,mc));
        return std::max(_mm_cvtsd_f64(peak),_mm_cvtsd_f64(_mm_unpackhi_pd(peak,peak)));
#else
        double peak=0;
        for(const auto& w:weights){
            double l=0,r=0;
            for(std::size_t k=taps;k-->0;){
                l+=w[k]*history[head+k][0];r+=w[k]*history[head+k][1];
                peak=std::max({peak,std::abs(l),std::abs(r)});
            }
        }
        return peak;
#endif
    }
public:
    static constexpr std::size_t delay_frames=taps-1;
    IntersampleGuard() noexcept {reset();}
    void reset() noexcept {history={};limits.fill(1.);head=tail=pending=0;gain=1;}
    bool configure(double rate,double ceiling_db,double release_ms) noexcept {
        if(!std::isfinite(rate)||rate<44100||rate>192000||!std::isfinite(ceiling_db)||ceiling_db< -12||ceiling_db>0||!std::isfinite(release_ms)||release_ms<10||release_ms>1000)return false;
        // Margin for float PCM conversion and floating-point roundoff.
        ceiling=std::pow(10.,ceiling_db/20.)*(1.-1e-6);
        release=-std::expm1(-1./(rate*release_ms*.001));
        margin=2.*(taps-1)*release;
        deep_scale=1./(1.+4.*margin);
        // If an entire window is quiet, the triangle bound is already
        // sufficient for any gain in [0,1]. Skip all phase convolutions.
        double norm=1.;
        for(const auto& w:weights){
            double sum=0;
            for(double v:w)sum+=std::abs(v);
            norm=std::max(norm,sum);
        }
        quiet=ceiling/norm;
        reset();return true;
    }
    double current_gain()const noexcept{return gain;}
    void process(double& left,double& right) noexcept {
        if(!std::isfinite(left))left=0;if(!std::isfinite(right))right=0;
        head=(head+taps-1)&(taps-1);
        history[head]=history[head+taps]={left,right};
        const double raw=std::max(std::abs(left),std::abs(right));
        double limit=raw>ceiling?ceiling/raw:1.;
        if(raw>quiet)tail=taps;
        if(tail){
            --tail;
            const double bound=peak_bound();
            // For prefix sums s[i] and gains g[i], summation by parts gives
            // s[last]*g[last] + sum s[i]*(g[i]-g[i+1]). With |s| <= bound,
            // the magnitude is <= bound*(g[0] + 2*sum of gain increases).
            // For window gain cap T, each increase is <= release AND
            // <= 4*T*release. Thus either T+margin or T*(1+4*margin)
            // may bound the gain term. The second avoids muting loud peaks.
            if(bound*(1.+margin)>ceiling){
                const double ratio=ceiling/bound;
                limit=std::min(limit,std::max(ratio-margin,ratio*deep_scale));
            }
        }
        limits[head]=limit;
        // At n, output n-(taps-1). Every reconstruction window containing that
        // sample has now been observed. Every member gets a gain <= that
        // window's target, so the reconstructed output is bounded by ceiling.
        if(limit<1.)pending=taps;
        double target=1.;
        if(pending){--pending;target=*std::min_element(limits.begin(),limits.end());}
        // Usual exponential release above 0.2, limited relative recovery
        // below that. Recover from a numeric zero only outside capped windows.
        const double step=gain==0.&&target==1.?1.:std::min(1.-gain,4.*gain);
        gain=std::min(target,gain+step*release);
        const auto& delayed=history[head+taps-1];
        left=delayed[0]*gain;right=delayed[1]*gain;
    }
};
}
