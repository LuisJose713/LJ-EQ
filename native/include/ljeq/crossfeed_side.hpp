#pragma once
#include <ljeq/crossfeed_plan.hpp>
#include <type_traits>
namespace ljeq {
// Build a copy, never modify the source. The caller validates both curves
// with the actual editor and checks routing before publishing the profile.
template<class Settings>
bool build_crossfeed_side(const Settings& source,unsigned level,unsigned low_kind,Settings& side,unsigned& selected) noexcept {
    if(source.count<5||source.count>LJEQ_MAX_BANDS||source.count>std::size(source.bands))return false;
    CrossfeedPlan plan{};
    using Band=std::remove_cvref_t<decltype(source.bands[0])>;
    if(!plan_crossfeed(std::span<const Band>(source.bands,source.count),level,plan))return false;
    if(plan.slot>=std::size(source.bands))return false;
    auto next=source;
    next.count=plan.count;
    next.bands[plan.slot]={plan.hz,plan.gain_db,1.,plan.slope,low_kind,1};
    side=next;selected=plan.slot;return true;
}
}
