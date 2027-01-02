#pragma once
#include <ljeq/endpoint_control.hpp>
#include <ljeq/dynamic_eq.hpp>
#include <ljeq/spatial_room.hpp>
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
    RoomMix room{};
    bool bypass_effects=false;
    // Only call on a render copy after validation. The stored snapshot
    // retains the complete editable curve and the unmodified dynamic bank.
    // The latency and release state of the endpoint guard stay independent.
    void prepare_render() noexcept {
        if(!bypass_effects)return;
        domain=0;first.bypass=1;first.mode=LJEQ_STEREO;first.balance=0;first.width=100;
        second=first;dynamic.emplace();room={};
    }
};
constexpr uint32_t native_magic=0x4e514a4c;
constexpr std::size_t native_header=16,native_band_bytes=52;
constexpr std::size_t native_max=native_header+endpoint_bytes+4+LJEQ_DYNAMIC_SLOTS*native_band_bytes+checksum;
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
    // Keep the exact v1 representation for dry profiles. Version 2 adds
    // three percentages and a flags byte inside the same checksum.
    if(profile.bypass_effects&&!profile.dynamic)return 0;
    const bool spatial=profile.room!=RoomMix{};
    const bool extended=spatial||profile.bypass_effects;
    if(spatial&&(!profile.dynamic||!profile.room.valid()||
       !room_supported(2,profile.domain,profile.first,profile.second)))return 0;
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
    put(out,p,native_magic,4);put(out,p,extended?2:1,4);put(out,p,size,4);put(out,p,mask,4);
    p+=size;
    if(extended)put(out,p,profile.room.front|(profile.room.rear<<8)|(profile.room.room<<16)|
                    (profile.bypass_effects?1u<<24:0u),4);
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
        if(bytes.size()<native_header+checksum)return false;
        const auto version=u32();
        if(version!=1&&version!=2)return false;
        const auto size=u32(),mask=u32();
        if(size>endpoint_bytes||mask>0xffffu||
           bytes.size()!=native_header+size+(version==2?4:0)+std::popcount(mask)*native_band_bytes+checksum)return false;
        envelope=bytes.subspan(p,size);p+=size;
        if(version==2){
            const auto mix=u32();
            if(mix>>25)return false;
            next.bypass_effects=(mix&(1u<<24))!=0;
            next.room={mix&255,(mix>>8)&255,(mix>>16)&255};
            if(!mix||!next.room.valid())return false;
        }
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
    if(next.room!=RoomMix{}&&!room_supported(2,eq.domain,eq.first,eq.second))return false;
    next.sequence=eq.sequence;next.domain=eq.domain;next.first=eq.first;next.second=eq.second;
    out=next;return true;
}
}
