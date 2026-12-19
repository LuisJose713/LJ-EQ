#pragma once
#include <ljeq/endpoint_control.hpp>
#include <ljeq/dynamic_eq.hpp>
#include <bit>
#include <optional>

namespace ljeq::wire {
// One CAPX user property, one revision. Older endpoint envelopes remain
// readable and inherit the separately latched advanced settings. An explicit
// empty bank clears all dynamics, including when returning to a static preset.
using NativeBands=std::array<ljeq_dynamic_band_v1,LJEQ_DYNAMIC_SLOTS>;
struct NativeProfile {
    uint64_t sequence=0;
    uint32_t domain=0;
    ljeq_settings_v1 first{},second{};
    std::optional<NativeBands> dynamic{};
};
constexpr uint32_t native_magic=0x4e514a4c;
constexpr std::size_t native_header=16,native_band_bytes=52;
constexpr std::size_t native_max=native_header+endpoint_bytes+LJEQ_DYNAMIC_SLOTS*native_band_bytes+checksum;
using NativeBytes=std::array<uint8_t,native_max>;
static_assert(LJEQ_DYNAMIC_SLOTS==16);
inline bool valid_native_bands(const NativeBands& bands,unsigned rate) noexcept {
    for(unsigned i=0;i<bands.size();++i){
        const auto& b=bands[i];
        if(!b.struct_size){if(b.enabled)return false;continue;}
        if(!DynamicEq::valid_band(rate,i,b))return false;
    }
    return true;
}
inline std::size_t encode_native(std::u16string_view id,const NativeProfile& profile,NativeBytes& packet) noexcept {
    StereoBytes body{};
    const auto n=encode_stereo(profile.domain,profile.first,profile.second,profile.sequence,body);
    if(!n)return 0;
    auto out=std::span<uint8_t>(packet);
    const auto offset=profile.dynamic?native_header:0;
    const auto size=encode_endpoint(id,std::span(body).first(n),out.subspan(offset));
    if(!size||!profile.dynamic)return size;
    const auto& bands=*profile.dynamic;
    if(!valid_native_bands(bands,44100))return 0;
    uint32_t mask=0;
    for(unsigned i=0;i<bands.size();++i)if(bands[i].struct_size)mask|=1u<<i;
    std::size_t p=0;
    put(out,p,native_magic,4);put(out,p,1,4);put(out,p,size,4);put(out,p,mask,4);
    p+=size;
    for(const auto& b:bands)if(b.struct_size){
        put(out,p,b.enabled,4);
        for(double x:{b.hz,b.q,b.threshold_db,b.range_db,b.attack_ms,b.release_ms})
            put(out,p,std::bit_cast<uint64_t>(x),8);
    }
    put(out,p,crc(out.first(p)),4);
    return p;
}
inline bool decode_native(std::span<const uint8_t> bytes,std::u16string_view id,NativeProfile& out) noexcept {
    if(bytes.size()<8||bytes.size()>native_max)return false;
    std::size_t p=0;
    const auto u32=[&](){return static_cast<uint32_t>(get(bytes,p,4));};
    auto envelope=bytes;
    NativeProfile next{};
    if(u32()==native_magic){
        if(bytes.size()<native_header+checksum||u32()!=1)return false;
        const auto size=u32(),mask=u32();
        if(size>endpoint_bytes||mask>0xffffu||
           bytes.size()!=native_header+size+std::popcount(mask)*native_band_bytes+checksum)return false;
        envelope=bytes.subspan(p,size);p+=size;
        auto& bands=next.dynamic.emplace();
        const auto f64=[&](){return std::bit_cast<double>(get(bytes,p,8));};
        for(unsigned i=0;i<bands.size();++i)if(mask&(1u<<i))
            bands[i]={sizeof(ljeq_dynamic_band_v1),u32(),f64(),f64(),f64(),f64(),f64(),f64()};
        const auto expected=crc(bytes.first(p));
        if(u32()!=expected||!valid_native_bands(bands,44100))return false;
    }
    std::span<const uint8_t> payload;
    StereoMessage eq{};
    if(!decode_endpoint(envelope,id,payload)||!decode_stereo(payload,eq))return false;
    next.sequence=eq.sequence;next.domain=eq.domain;next.first=eq.first;next.second=eq.second;
    out=next;return true;
}
}
