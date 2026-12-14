#pragma once
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <span>
namespace ljeq::macos {
// Single audio callback owns state. Linked stereo sample-peak protection,
// immediate attack, 80 ms release constant, 10 ms startup ramp.
// Not a true-peak or lookahead limiter. No allocation, locks or I/O.
class OutputGuard {
    // At 192 kHz the last float increments of an 80 ms release round to
    // zero well before the metering threshold. Keep the envelope in double.
    double gain_=1,fade_=0,release_=0,step_=0;
    static constexpr float ceiling=.8f;
public:
    bool prepare(unsigned rate)noexcept{
        step_=0;
        if(rate<44100||rate>192000)return false;
        gain_=1;fade_=0;
        release_=-std::expm1(-1./(.08*rate));
        step_=100./rate;return true;
    }
    bool process(std::span<const float> in,std::span<float> out,std::uint64_t& limited)noexcept{
        limited=0;
        if(step_<=0||in.size()!=out.size()||in.size()%2||
            !std::all_of(in.begin(),in.end(),[](float v){return std::isfinite(v);})){
            std::fill(out.begin(),out.end(),0.f);return false;
        }
        for(std::size_t i=0;i<in.size();i+=2){
            const float l=in[i],r=in[i+1];
            const float peak=std::max(std::abs(l),std::abs(r));
            const double target=peak>ceiling?double(ceiling)/peak:1.;
            gain_=target<gain_?target:std::min(target,gain_+release_*(1.-gain_));
            fade_=std::min(1.,fade_+step_);
            if(gain_<.99999)limited+=(l!=0)+(r!=0);
            out[i]=std::clamp(static_cast<float>(l*gain_*fade_),-ceiling,ceiling);
            out[i+1]=std::clamp(static_cast<float>(r*gain_*fade_),-ceiling,ceiling);
        }
        return true;
    }
};
}
