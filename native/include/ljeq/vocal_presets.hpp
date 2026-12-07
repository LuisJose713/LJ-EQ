#pragma once
#include <ljeq/advanced_profile.hpp>
#include <ljeq/vocal_natural.hpp>
namespace ljeq {
enum class VocalFocus { reduce_center, focus_center, reduce_natural, focus_natural };
inline bool vocal_preset(const ljeq_settings_v1& reference,unsigned rate,unsigned selected,VocalFocus mode,AdvancedProfile& out,unsigned intensity=100) noexcept {
    const bool natural=mode==VocalFocus::reduce_natural||mode==VocalFocus::focus_natural;
    if(!natural&&(mode!=VocalFocus::reduce_center&&mode!=VocalFocus::focus_center))return false;
    if(intensity==0||intensity>100||(!natural&&intensity!=100))return false;
    auto flat=reference;
    flat.mode=LJEQ_STEREO;flat.balance=0;flat.width=100;flat.bypass=0;flat.preamp_db=0;
    for(unsigned i=0;i<flat.count&&i<LJEQ_MAX_BANDS;++i){flat.bands[i].gain_db=0;flat.bands[i].enabled=1;}
    EditorModel model;if(!model.bind(rate,flat)||selected>=flat.count)return false;
    AdvancedProfile p{};p.domain=LJEQ_EQ_MS;p.first=p.second=flat;
    p.first_selected=p.second_selected=selected;
    if(natural){
        const bool focus=mode==VocalFocus::focus_natural;
        double preamp=0;
        if(!natural_vocal_preamp(reference.preamp_db,preamp))return false;
        p.first.preamp_db=p.second.preamp_db=preamp;
        NaturalVocalShape shape{};
        if(!natural_vocal_shape_at(focus,intensity,shape))return false;
        unsigned slot=0;
        for(unsigned i=1;i<flat.count;++i)
            if(std::abs(std::log(flat.bands[i].hz/shape.hz))<std::abs(std::log(flat.bands[slot].hz/shape.hz)))slot=i;
        auto& cut=focus?p.second:p.first;
        cut.bands[slot]={shape.hz,shape.gain_db,shape.q,.85,LJEQ_BELL,1};
        p.first_selected=p.second_selected=slot;
        p.active=focus?0u:1u;
        if(!model.bind(rate,p.first)||!model.bind(rate,p.second))return false;
        out=p;return true;
    }
    // Approximate center isolation, not stem separation. Keep editable
    // filters flat and attenuate only the unwanted component by 24 dB.
    if(mode==VocalFocus::reduce_center){p.first.preamp_db=-24;p.active=1;}
    else {p.second.preamp_db=-24;p.active=0;}
    out=p;return true;
}
}
