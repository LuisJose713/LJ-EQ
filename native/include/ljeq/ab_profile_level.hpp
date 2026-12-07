#pragma once
#include <ljeq/ab_level.hpp>
#include <ljeq/advanced_profile.hpp>
namespace ljeq {
// Read-only estimates for linked, active static EQ with neutral stereo.
inline bool estimate_ab_profiles(const AdvancedProfile& reference,const AdvancedProfile& current,unsigned rate,ABLevel& out) noexcept {
    const auto supported=[](const AdvancedProfile& p){
        return p.domain==0&&p.active==0&&!p.first.bypass&&!p.dynamic_enabled()&&AdvancedProfileCodec::neutral(p.first);
    };
    if(!supported(reference)||!supported(current))return false;
    EditorModel a,b;
    if(!a.bind(rate,reference.first)||!b.bind(rate,current.first))return false;
    std::array<double,601> ra{},rb{};
    if(!a.curve(ra)||!b.curve(rb))return false;
    return estimate_ab_level(ra,rb,reference.first.preamp_db,current.first.preamp_db,out);
}
}
