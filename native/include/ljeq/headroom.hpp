#pragma once
#include <ljeq/editor_model.hpp>
#include <array>
namespace ljeq {
// Static frequency-response estimate, not a time-domain or true-peak limiter.
// Evaluate the combined EQ (not the sum of individual positive gains).
struct Headroom { double peak_db=0,preamp_db=0; bool limited=false; };
inline bool estimate_headroom(const ljeq_settings_v1& settings,unsigned rate,Headroom& out) noexcept {
    Prepared p{};
    if(!EditorModel::coefficients(settings,rate,p)||settings.bypass)return false;
    auto neutral=settings;neutral.preamp_db=0;
    double peak=0;
    // Include the current rate and common alternate system-effect rates.
    for(unsigned fs:std::array<unsigned,5>{rate,44100,48000,96000,192000}){
        if(!EditorModel::coefficients(neutral,fs,p))return false;
        auto sample=[&](double hz){
            const auto z=std::polar(1.,-2*std::numbers::pi*hz/fs),z2=z*z;
            double db=0;
            for(unsigned j=0;j<p.count;++j){
                const auto& c=p.stages[j];
                db+=20*std::log10(std::abs((c.b0+c.b1*z+c.b2*z2)/(1.+c.a1*z+c.a2*z2)));
            }
            peak=std::max(peak,db);
        };
        sample(0);sample(fs*.5);
        for(unsigned i=0;i<=4096;++i)sample(20*std::pow((fs*.5)/20.,double(i)/4096));
        for(unsigned j=0;j<settings.count;++j)sample(settings.bands[j].hz);
    }
    if(!std::isfinite(peak))return false;
    // Leave 1 dB of estimated margin. Never raise an existing preamp.
    const double needed=-std::ceil((peak+1.)*10.)/10.;
    out={peak,std::max(-24.,std::min(settings.preamp_db,needed)),needed< -24.};
    return true;
}
}
