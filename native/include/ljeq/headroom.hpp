#pragma once
#include <ljeq/editor_model.hpp>
#include <ljeq/response_peak.hpp>
#include <array>
#include <limits>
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
            const auto point=ResponsePoint::at(2*std::numbers::pi*hz/fs);
            double db=0;
            for(unsigned j=0;j<p.count;++j){
                ResponseValue value{};
                if(!evaluate_biquad(p.stages[j],point,false,value))return std::numeric_limits<double>::quiet_NaN();
                db+=value.db;
            }
            return db;
        };
        double refined=0;
        if(!refined_response_peak(fs*.5,sample,refined))return false;
        peak=std::max(peak,refined);
        // Keep the exact configured band centres as additional candidates.
        for(unsigned j=0;j<settings.count;++j){
            const double db=sample(settings.bands[j].hz);
            if(!std::isfinite(db))return false;
            peak=std::max(peak,db);
        }
    }
    if(!std::isfinite(peak))return false;
    // Leave 1 dB of estimated margin. Never raise an existing preamp.
    const double needed=-std::ceil((peak+1.)*10.)/10.;
    out={peak,std::max(-24.,std::min(settings.preamp_db,needed)),needed< -24.};
    return true;
}
}
