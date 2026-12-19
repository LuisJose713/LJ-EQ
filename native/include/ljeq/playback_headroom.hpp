#pragma once
#include <ljeq/advanced_profile.hpp>

namespace ljeq {
// Producer thread only. Estimate the combined response at the stream rate,
// including both endpoints and every filter centre. Keep the saved EQ intact.
// The sample limiter remains in place for transients and inter-grid peaks.
inline double playback_trim(const ljeq_settings_v1& s,unsigned rate) noexcept {
    if(s.bypass||s.count>LJEQ_MAX_BANDS)return 0;
    bool boost=false;
    for(unsigned i=0;i<s.count;++i)boost|=s.bands[i].enabled&&s.bands[i].gain_db>0;
    if(!boost)return 0;
    Prepared p{};
    if(!EditorModel::coefficients(s,rate,p))return 0;
    std::array<unsigned,LJEQ_MAX_BANDS> active{};
    unsigned n=0;
    for(unsigned i=0;i<s.count;++i)if(p.stages[i]!=Coeff{})active[n++]=i;
    double peak=0;
    auto sample=[&](double hz){
        const auto point=ResponsePoint::at(2*std::numbers::pi*hz/rate);
        double db=0;
        for(unsigned j=0;j<n;++j){
            ResponseValue v{};
            if(!evaluate_biquad(p.stages[active[j]],point,false,v))return;
            db+=v.db;
        }
        peak=std::max(peak,db);
    };
    sample(0);sample(rate*.5);
    for(unsigned j=0;j<n;++j)sample(s.bands[active[j]].hz);
    const double step=std::pow(1000.,1./320.);
    double hz=20;
    for(unsigned i=0;i<=320;++i,hz*=step)sample(hz);
    // Ease into one dB of reserve. Never add makeup gain to a cut.
    const double net=std::max(0.,peak+s.preamp_db);
    return net+std::min(net,1.);
}
inline double protect_playback(AdvancedProfile& p,unsigned rate) noexcept {
    if(!wire::valid(p.first)||(p.domain&&!wire::valid(p.second)))return 0;
    double trim=playback_trim(p.first,rate);
    if(p.domain)trim=std::max(trim,playback_trim(p.second,rate));
    // A common trim preserves the L/R or M/S balance. Leave bypass untouched.
    if(!p.first.bypass)trim=std::min(trim,24.+p.first.preamp_db);
    if(p.domain&&!p.second.bypass)trim=std::min(trim,24.+p.second.preamp_db);
    if(trim<1.e-7)return 0;
    if(!p.first.bypass)p.first.preamp_db=std::max(-24.,p.first.preamp_db-trim);
    if(p.domain&&!p.second.bypass)p.second.preamp_db=std::max(-24.,p.second.preamp_db-trim);
    return trim;
}
}
