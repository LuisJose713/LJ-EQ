#pragma once
#include <ljeq/advanced_profile.hpp>
#include <ljeq/headroom.hpp>

namespace ljeq {
// Producer thread only. Estimate the combined response at the stream rate,
// including both endpoints and every filter centre. Keep the saved EQ intact.
// The sample limiter remains in place for transients and inter-grid peaks.
inline double playback_trim(const ljeq_settings_v1& s,unsigned rate) noexcept {
    if(s.bypass||s.count>LJEQ_MAX_BANDS)return 0;
    bool boost=false;
    for(unsigned i=0;i<s.count;++i)boost|=s.bands[i].enabled&&(s.bands[i].gain_db>0||fixed_gain(s.bands[i].kind));
    if(!boost)return 0;
    double peak=0;
    if(!eq_peak_db(s,rate,PeakGrid::interactive,peak))return 0;
    // Ease into one dB of reserve. Never add makeup gain to a cut.
    const double net=std::max(0.,peak+s.preamp_db);
    return net+std::min(net,1.);
}
// A runtime gain is separate from the editable [-24,0] dB preamp.
// Overlapping boosts can exceed that range, even with modest individual gains.
inline double playback_attenuation(const ljeq_settings_v1& first,const ljeq_settings_v1* second,
                                   unsigned rate) noexcept {
    if(!wire::valid(first)||(second&&!wire::valid(*second)))return 0;
    double trim=playback_trim(first,rate);
    if(second)trim=std::max(trim,playback_trim(*second,rate));
    return trim<1.e-7?0:trim;
}
inline double playback_attenuation(const AdvancedProfile& p,unsigned rate) noexcept {
    return playback_attenuation(p.first,p.domain?&p.second:nullptr,rate);
}
// For callers that need a representable, persistable profile only.
inline double protect_playback(AdvancedProfile& p,unsigned rate) noexcept {
    double trim=playback_attenuation(p,rate);
    // A common trim preserves the L/R or M/S balance. Leave bypass untouched.
    if(!p.first.bypass)trim=std::min(trim,24.+p.first.preamp_db);
    if(p.domain&&!p.second.bypass)trim=std::min(trim,24.+p.second.preamp_db);
    if(trim<1.e-7)return 0;
    if(!p.first.bypass)p.first.preamp_db=std::max(-24.,p.first.preamp_db-trim);
    if(p.domain&&!p.second.bypass)p.second.preamp_db=std::max(-24.,p.second.preamp_db-trim);
    return trim;
}
}
