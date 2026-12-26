#pragma once
#include <ljeq/headroom.hpp>
#include <algorithm>
#include <cmath>
#include <span>
namespace ljeq {
// Rank the three largest positive contributions at the combined peak.
// Evaluate every original slot at that same frequency, including cuts.
// Run only on explicit analysis, never on paint or in the audio callback.
struct PeakContributions {
    struct Band {unsigned index=0;double db=0;};
    std::array<Band,3> strongest{};
    double hz=0,peak_db=0,other_db=0;
};
inline bool peak_contributions(const ljeq_settings_v1& s,unsigned rate,PeakContributions& out) noexcept {
    PeakContributions next{};
    if(!eq_peak_db(s,rate,PeakGrid::interactive,next.peak_db,&next.hz))return false;
    if(next.peak_db<.05){out=next;return true;}
    Prepared p{};
    if(!EditorModel::coefficients(s,rate,p))return false;
    const auto point=ResponsePoint::at(2*std::numbers::pi*next.hz/rate);
    for(unsigned i=0;i<p.count;++i){
        if(p.stages[i]==Coeff{})continue;
        ResponseValue v{};
        if(!evaluate_biquad(p.stages[i],point,false,v))return false;
        if(v.db<.05)continue;
        PeakContributions::Band item{i,v.db};
        for(auto& slot:next.strongest)if(item.db>slot.db)std::swap(item,slot);
    }
    next.other_db=next.peak_db;
    for(const auto& slot:next.strongest)next.other_db-=slot.db;
    out=next;return true;
}
// UI-only deterministic advisor. Input peak is the existing static EQ estimate
// without preamp; never interpret it as measured output or true peak.
struct AdvisorBand { double hz=0, gain_db=0; bool enabled=false; };
struct AudioAdvice {
    double eq_peak_db=0, current_preamp_db=0, recommended_preamp_db=0;
    double strongest_boost_hz=0, strongest_boost_db=0;
    bool margin_limited=false;
};
inline bool audio_advice(double peak,double preamp,std::span<const AdvisorBand> bands,AudioAdvice& out) noexcept {
    if(!std::isfinite(peak)||peak<0||peak>24*LJEQ_MAX_BANDS||!std::isfinite(preamp)||preamp< -24||preamp>0||bands.empty()||bands.size()>LJEQ_MAX_BANDS)return false;
    AudioAdvice next{};
    next.eq_peak_db=peak;next.current_preamp_db=preamp;
    const double needed=-std::ceil((peak+1)*10)/10;
    next.recommended_preamp_db=std::max(-24.,std::min(preamp,needed));
    next.margin_limited=needed< -24;
    for(const auto& b:bands){
        if(!std::isfinite(b.hz)||b.hz<20||b.hz>20000||!std::isfinite(b.gain_db)||std::abs(b.gain_db)>24)return false;
        if(b.enabled&&b.gain_db>next.strongest_boost_db){next.strongest_boost_db=b.gain_db;next.strongest_boost_hz=b.hz;}
    }
    out=next;return true;
}
}
