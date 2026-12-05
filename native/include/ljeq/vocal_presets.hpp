#pragma once
#include <ljeq/advanced_profile.hpp>
namespace ljeq {
enum class VocalFocus { reduce_center, focus_center };
inline bool vocal_preset(const ljeq_settings_v1& reference,unsigned rate,unsigned selected,VocalFocus mode,AdvancedProfile& out) noexcept {
    if(mode!=VocalFocus::reduce_center&&mode!=VocalFocus::focus_center)return false;
    auto flat=reference;
    flat.mode=LJEQ_STEREO;flat.balance=0;flat.width=100;flat.bypass=0;flat.preamp_db=0;
    for(unsigned i=0;i<flat.count&&i<LJEQ_MAX_BANDS;++i){flat.bands[i].gain_db=0;flat.bands[i].enabled=1;}
    EditorModel model;if(!model.bind(rate,flat)||selected>=flat.count)return false;
    AdvancedProfile p{};p.domain=LJEQ_EQ_MS;p.first=p.second=flat;
    p.first_selected=p.second_selected=selected;
    // Approximate center isolation, not stem separation. Keep editable
    // filters flat and attenuate only the unwanted component by 24 dB.
    if(mode==VocalFocus::reduce_center){p.first.preamp_db=-24;p.active=1;}
    else {p.second.preamp_db=-24;p.active=0;}
    out=p;return true;
}
}
