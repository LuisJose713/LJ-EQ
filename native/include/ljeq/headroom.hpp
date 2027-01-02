#pragma once
#include <ljeq/editor_model.hpp>
#include <ljeq/response_peak.hpp>
#include <array>
#include <limits>
namespace ljeq {
// Static frequency-response estimate, not a time-domain or true-peak limiter.
// Evaluate the combined EQ (not the sum of individual positive gains).
struct Headroom { double peak_db=0,preamp_db=0; bool limited=false; };

// Control thread. Ignore preamp, keep only non-identity stages. With at
// most 31 filters of +/-24 dB the product of power ratios fits in double.
// One logarithm per frequency, even for a full bank.
inline bool eq_peak_db(const ljeq_settings_v1& settings,unsigned rate,PeakGrid grid,double& peak,
                       double* peak_hz=nullptr) noexcept {
    Prepared p{};
    if(settings.bypass||!EditorModel::coefficients(settings,rate,p))return false;
    std::array<double,max_stages> centres{};
    unsigned count=0;
    for(unsigned i=0;i<p.count;++i){
        if(p.stages[i]==Coeff{})continue;
        // Cascaded sections share the original cutoff.
        centres[count]=i<settings.count?settings.bands[i].hz:20.;
        p.stages[count++]=p.stages[i];
    }
    if(!count){peak=0;if(peak_hz)*peak_hz=0;return true;}
    std::sort(centres.begin(),centres.begin()+count);
    const auto sample=[&](double hz){
        const auto point=ResponsePoint::at(2*std::numbers::pi*hz/rate);
        double power=1;
        for(unsigned i=0;i<count;++i){
            const auto& c=p.stages[i];
            double nr,ni,dr,di;
            response_detail::polynomial(c.b0,c.b1,c.b2,point,nr,ni);
            response_detail::polynomial(1.,c.a1,c.a2,point,dr,di);
            const double den=dr*dr+di*di;
            if(!(den>0))return std::numeric_limits<double>::quiet_NaN();
            power*=(nr*nr+ni*ni)/den;
        }
        // Exact DC, Nyquist and notch zeros are valid minima.
        return power>=0?10*std::log10(std::max(power,1.e-60)):std::numeric_limits<double>::quiet_NaN();
    };
    return refined_response_peak(rate*.5,sample,peak,grid,{centres.data(),count},peak_hz);
}

inline bool estimate_headroom(const ljeq_settings_v1& settings,unsigned rate,Headroom& out,
                              PeakGrid grid=PeakGrid::dense) noexcept {
    double peak=0;
    // Include a nonstandard current rate, without sampling standard rates twice.
    const std::array<unsigned,7> rates{rate,44100,48000,88200,96000,176400,192000};
    for(std::size_t i=0;i<rates.size();++i){
        if(i&&rates[i]==rate)continue;
        double refined=0;
        if(!eq_peak_db(settings,rates[i],grid,refined))return false;
        peak=std::max(peak,refined);
    }
    // Leave 1 dB of estimated margin. Never raise an existing preamp.
    const double needed=-std::ceil((peak+1.)*10.)/10.;
    out={peak,std::max(-24.,std::min(settings.preamp_db,needed)),needed< -24.};
    return true;
}
}
