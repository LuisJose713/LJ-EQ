#pragma once
#include <ljeq/playback_headroom.hpp>
#include <ljeq/system_profile.hpp>
#include <complex>
#include <limits>
#include <numbers>
#include <vector>

namespace ljeq {
// The optional FIR replaces only the linked static bank. Its odd length
// makes the centre (and the dry reference for Delta) an exact sample.
inline constexpr unsigned linear_phase_delay(unsigned rate) noexcept {
    return rate<=48000?4096:rate<=96000?8192:16384;
}
inline bool linear_phase_compatible(const AdvancedProfile& p,unsigned rate,unsigned channels) noexcept {
    return channels==2&&rate>=44100&&rate<=192000&&!p.domain&&!p.dynamic_enabled()&&
           !p.first.bypass&&AdvancedProfileCodec::neutral(p.first);
}
namespace linear_detail {
// Both transforms take real even data. The sign convention is immaterial.
inline void transform(std::vector<std::complex<double>>& data) noexcept {
    const auto n=data.size();
    for(std::size_t i=1,j=0;i<n;++i){
        std::size_t bit=n>>1;
        for(;j&bit;bit>>=1)j^=bit;
        j^=bit;
        if(i<j)std::swap(data[i],data[j]);
    }
    for(std::size_t width=2;width<=n;width*=2){
        const auto step=std::polar(1.,2*std::numbers::pi/width);
        for(std::size_t block=0;block<n;block+=width){
            std::complex<double> power=1.;
            for(std::size_t i=block;i<block+width/2;++i){
                const auto a=data[i],b=data[i+width/2]*power;
                data[i]=a+b;data[i+width/2]=a-b;
                power*=step;
            }
        }
    }
}
}

// Publication worker only. Sample the magnitude of the same prepared
// biquads as the editor. Zero phase before the causal shift. A short cosine
// taper suppresses truncation ringing from narrow, low-frequency filters.
inline std::vector<float> linear_phase_impulse(const AdvancedProfile& profile,unsigned rate,
        const MonitorOptions& options,double trim){
    Prepared p{};
    if(!linear_phase_compatible(profile,rate,2)||!EditorModel::coefficients(profile.first,rate,p)||
       !std::isfinite(trim)||trim<0||!std::isfinite(options.match_db)||options.match_db<0||options.match_db>48)return {};
    unsigned stages=0;
    for(unsigned j=0;j<p.count;++j)if(p.stages[j]!=Coeff{})p.stages[stages++]=p.stages[j];
    const double dry=p.gain*std::pow(10.,-(trim+options.match_db)/20.);
    const auto d=linear_phase_delay(rate),n=4*d;
    std::vector<float> impulse(2*d+1);
    if(!stages){impulse[d]=options.delta?0.f:static_cast<float>(dry);return impulse;}
    std::vector<std::complex<double>> data(n);
    for(unsigned i=0;i<=n/2;++i){
        const double angle=2*std::numbers::pi*i/n,x=std::cos(angle),y=std::sin(angle);
        double power=1.;
        for(unsigned j=0;j<stages;++j){
            const auto& c=p.stages[j];
            const double nr=(c.b0+c.b2)*x+c.b1,ni=(c.b0-c.b2)*y;
            const double dr=(1+c.a2)*x+c.a1,di=(1-c.a2)*y;
            const double divisor=dr*dr+di*di;
            if(!(divisor>0))return {};
            power*=(nr*nr+ni*ni)/divisor;
        }
        const double value=dry*std::sqrt(power);
        if(!std::isfinite(value))return {};
        data[i]=value;
        if(i&&i<n/2)data[n-i]=value;
    }
    linear_detail::transform(data);
    for(unsigned k=0;k<=d;++k){
        const double window=k<=3*d/4?1.:.5-.5*std::cos(std::numbers::pi*(4.*k/d));
        const double sample=data[k].real()*window/n-(options.delta&&!k?dry:0.);
        if(!std::isfinite(sample)||std::abs(sample)>std::numeric_limits<float>::max())return {};
        impulse[d-k]=impulse[d+k]=static_cast<float>(sample);
    }
    // Recheck the actual finite, quantized impulse, never just the target.
    // Narrow notches can ring above the original static response. Only cut.
    std::fill(data.begin(),data.end(),0.);
    data[0]=impulse[d];
    for(unsigned k=1;k<=d;++k)data[k]=data[n-k]=impulse[d+k];
    linear_detail::transform(data);
    double peak=1.;
    for(unsigned k=0;k<=n/2;++k){
        if(!std::isfinite(data[k].real()))return {};
        peak=std::max(peak,std::abs(data[k].real()));
    }
    if(peak>1.)for(auto& value:impulse)value=static_cast<float>(value/peak);
    return impulse;
}
}
