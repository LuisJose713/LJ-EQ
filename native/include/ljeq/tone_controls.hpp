#pragma once
#include <ljeq/headroom.hpp>
namespace ljeq {
struct ToneControls {
    unsigned bass=0,fidelity=0;
    bool active()const noexcept{return bass||fidelity;}
    bool operator==(const ToneControls&)const=default;
};
enum class ToneResult { ok,invalid,capacity,headroom };
inline bool same_curve(const ljeq_settings_v1& a,const ljeq_settings_v1& b) noexcept{
    if(a.count!=b.count||a.count>LJEQ_MAX_BANDS||a.preamp_db!=b.preamp_db)return false;
    for(unsigned i=0;i<a.count;++i){
        const auto& x=a.bands[i];const auto& y=b.bands[i];
        if(x.hz!=y.hz||x.gain_db!=y.gain_db||x.kind!=y.kind||x.q!=y.q||x.slope!=y.slope||x.enabled!=y.enabled)return false;
    }
    return true;
}
// Build on the original linked curve, never on the last slider value.
// Only the control thread performs the headroom sweep.
inline ToneResult render_tone(const ljeq_settings_v1& base,unsigned rate,ToneControls knobs,ljeq_settings_v1& output) noexcept{
    Prepared check{};
    if(knobs.bass>100||knobs.fidelity>100||!EditorModel::coefficients(base,rate,check))return ToneResult::invalid;
    if(!knobs.active()){output=base;return ToneResult::ok;}
    if(base.bypass)return ToneResult::invalid;
    auto s=base;
    const auto add=[&](ljeq_band_v1 filter){
        if(s.count<LJEQ_MAX_BANDS){s.bands[s.count++]=filter;return true;}
        // At capacity prefer a neutral enabled slot. Keep disabled user filters.
        unsigned slot=s.count;
        for(unsigned i=0;i<s.count;++i){
            const auto& b=s.bands[i];
            if(!b.enabled||fixed_gain(b.kind)||b.gain_db!=0)continue;
            if(slot==s.count||std::abs(std::log(b.hz/filter.hz))<std::abs(std::log(s.bands[slot].hz/filter.hz)))slot=i;
        }
        if(slot<s.count){s.bands[slot]=filter;return true;}
        // Existing shelf layouts (including 16-band presets) can share a shelf.
        if(filter.kind!=LJEQ_BELL)for(unsigned i=0;i<s.count;++i){
            auto& b=s.bands[i];
            if(b.enabled&&b.kind==filter.kind&&b.hz>=filter.hz*.25&&b.hz<=filter.hz*2.&&
               b.gain_db+filter.gain_db<=LJEQ_MAX_BAND_GAIN_DB){
                b.gain_db+=filter.gain_db;return true;
            }
        }
        return false;
    };
    if(knobs.bass&&!add({96.,.06*knobs.bass,1.,.82,LJEQ_LOW,1}))return ToneResult::capacity;
    if(knobs.fidelity){
        if(!add({6200.,.028*knobs.fidelity,1.,.74,LJEQ_HIGH,1}))return ToneResult::capacity;
        // A broad presence bell complements the shelf where a slot is available.
        add({2700.,.014*knobs.fidelity,.85,.85,LJEQ_BELL,1});
    }
    Headroom room{};
    if(!estimate_headroom(s,rate,room)||room.limited)return ToneResult::headroom;
    s.preamp_db=room.preamp_db;
    output=s;
    return ToneResult::ok;
}
struct ToneLayer {
    ljeq_settings_v1 base{},rendered{};
    ToneControls knobs{};
};
}
