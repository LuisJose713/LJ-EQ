#pragma once
#include <ljeq/advanced_profile.hpp>
#include <ljeq/crossfeed_side.hpp>
namespace ljeq {
// Explicit linked-stereo to Mid/Side profile conversion. Preserve the
// complete Mid curve, original preamp and non-neutral Side filters.
// Refuse split/dynamic/bypassed profiles instead of silently dropping data.
inline bool crossfeed_profile(const AdvancedProfile& source,unsigned rate,unsigned selected,unsigned level,AdvancedProfile& out) noexcept {
    if(source.domain||source.active||source.has_dynamic()||source.first.bypass||
       !AdvancedProfileCodec::neutral(source.first)||selected>=source.first.count)return false;
    Prepared prepared{};
    if(!EditorModel::coefficients(source.first,rate,prepared))return false;
    auto next=source;
    if(!build_crossfeed_side(source.first,level,LJEQ_LOW,next.second,next.second_selected))return false;
    if(!EditorModel::coefficients(next.second,rate,prepared))return false;
    next.domain=LJEQ_EQ_MS;next.active=1;next.first_selected=selected;
    out=next;return true;
}
}
