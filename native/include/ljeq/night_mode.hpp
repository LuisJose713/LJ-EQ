#pragma once
#include <ljeq/advanced_profile.hpp>

namespace ljeq {
// Leave the static EQ and custom dynamics alone. Only recognize a complete
// preset. A manually edited bank becomes user data, including disabled slots.
inline constexpr unsigned night_start=LJEQ_DYNAMIC_SLOTS-4;
inline constexpr std::array<const wchar_t*,4> night_names{
    L"Desactivado",L"Suave",L"Medio",L"Intenso"};
namespace night_detail {
inline auto bank(unsigned level) noexcept {
    const double depth=2.*level, threshold=-18.-3.*level;
    using Band=ljeq_dynamic_band_v1;
    return std::array<Band,4>{{
        {sizeof(Band),1,75,.60,threshold,-1.5*depth,8,350},
        {sizeof(Band),1,350,.55,threshold,-depth,6,260},
        {sizeof(Band),1,1800,.55,threshold,-.65*depth,4,200},
        {sizeof(Band),1,7400,.60,threshold,-depth,3,180}
    }};
}
}
inline unsigned night_level(const DynamicBands& bands) noexcept {
    for(unsigned level=1;level<night_names.size();++level){
        const auto bank=night_detail::bank(level);
        bool match=true;
        for(unsigned i=0;i<bank.size();++i)
            match&=same_dynamic_band(bands[night_start+i],bank[i]);
        if(match)return level;
    }
    return 0;
}
inline bool set_night(DynamicBands& bands,unsigned rate,unsigned level) noexcept {
    if(level>=night_names.size())return false;
    const auto current=night_level(bands);
    if(level==current)return true;
    if(!current)for(unsigned i=night_start;i<bands.size();++i)
        if(bands[i].struct_size)return false;
    const auto bank=night_detail::bank(level);
    if(level)for(unsigned i=0;i<bank.size();++i)
        if(!DynamicEq::valid_band(rate,night_start+i,bank[i]))return false;
    for(unsigned i=0;i<bank.size();++i)
        bands[night_start+i]=level?bank[i]:ljeq_dynamic_band_v1{};
    return true;
}
}
