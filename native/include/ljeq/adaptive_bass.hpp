#pragma once
#include <ljeq/advanced_profile.hpp>

namespace ljeq {
// Two linked, independent detectors on the post-EQ signal. Stay out of
// slots 13-16 used by night mode. No extra audio thread or profile format.
inline constexpr unsigned adaptive_bass_start=10;
inline constexpr std::array<const wchar_t*,4> adaptive_bass_names{
    L"Desactivado",L"Suave",L"Equilibrado",L"Firme"};
namespace adaptive_bass_detail {
using Band=ljeq_dynamic_band_v1;
// Let the onset through, then reduce sustained sub-bass more than kick.
// Keep detector shape and timing across levels to preserve their history.
inline std::array<Band,2> bank(unsigned level) noexcept {
    const double depth=level;
    return {{
        {sizeof(Band),1,42.,1.15,-15.,-1.5*depth,27.,210.},
        {sizeof(Band),1,85.,1.40,-14.,-depth,16.,160.}
    }};
}
}
inline unsigned adaptive_bass_level(const DynamicBands& bands) noexcept {
    for(unsigned level=1;level<adaptive_bass_names.size();++level){
        const auto bank=adaptive_bass_detail::bank(level);
        if(same_dynamic_band(bands[adaptive_bass_start],bank[0])&&
           same_dynamic_band(bands[adaptive_bass_start+1],bank[1]))return level;
    }
    return 0;
}
// Only replace a complete recognized pair. A disabled custom filter or
// a manual change to either slot belongs to the user, even on removal.
inline bool set_adaptive_bass(DynamicBands& bands,unsigned rate,unsigned level) noexcept {
    if(level>=adaptive_bass_names.size())return false;
    const auto current=adaptive_bass_level(bands);
    if(!current&&!level)return true;
    const auto bank=adaptive_bass_detail::bank(level);
    for(unsigned i=0;i<bank.size();++i){
        const auto slot=adaptive_bass_start+i;
        if(!current&&bands[slot].struct_size)return false;
        if(level&&!DynamicEq::valid_band(rate,slot,bank[i]))return false;
    }
    for(unsigned i=0;i<bank.size();++i)
        bands[adaptive_bass_start+i]=level?bank[i]:ljeq_dynamic_band_v1{};
    return true;
}
}
