#pragma once
#include <ljeq/ab_level.hpp>
#include <ljeq/playback_headroom.hpp>
namespace ljeq {
// Read-only estimates for linked, active static EQ with neutral stereo.
inline bool estimate_ab_profiles(const AdvancedProfile& saved,const AdvancedProfile& visible,unsigned rate,
                                 ABLevel& out,bool editing_a=false,bool apply_playback_trim=true) noexcept {
    // The compare slot holds B when A is being edited.
    const auto& reference=editing_a?visible:saved;
    const auto& current=editing_a?saved:visible;
    const auto supported=[](const AdvancedProfile& p){
        return p.domain==0&&p.active==0&&!p.first.bypass&&!p.dynamic_enabled()&&AdvancedProfileCodec::neutral(p.first);
    };
    if(!supported(reference)||!supported(current))return false;
    EditorModel a,b;
    if(!a.bind(rate,reference.first)||!b.bind(rate,current.first))return false;
    std::array<double,601> ra{},rb{};
    if(!a.curve(ra)||!b.curve(rb))return false;
    if(!apply_playback_trim)return estimate_ab_level(ra,rb,reference.first.preamp_db,current.first.preamp_db,out);
    return estimate_ab_level(ra,rb,reference.first.preamp_db,current.first.preamp_db,out,
                             playback_attenuation(reference,rate),playback_attenuation(current,rate));
}
}
