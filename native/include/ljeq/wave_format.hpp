#pragma once
#include <cstdint>
#include <span>
#include <cstddef>
#include <array>
#include <bit>
#include <cmath>
#include <algorithm>

namespace ljeq {
enum class SampleType { pcm_integer, ieee_float };
struct WaveFormat {
    SampleType type;
    std::uint32_t rate;
    std::uint16_t channels, container_bits, valid_bits, frame_bytes;
    std::uint32_t surround_mask=0;
    constexpr bool operator==(const WaveFormat&) const noexcept = default;
};
// Both layouts carry FL FR FC LFE followed by BL BR or SL SR.
// Six-channel decoding must be explicitly requested by the capture route.
inline constexpr bool surround51(const WaveFormat& f) noexcept {
    return f.channels==6&&(f.surround_mask==0x3f||f.surround_mask==0x60f);
}
inline bool parse_wave_format(std::span<const std::uint8_t> b,WaveFormat& out,bool allow_surround=false) noexcept {
    if(b.size()<18)return false;
    auto u16=[&](std::size_t i){return std::uint16_t(b[i]|(std::uint16_t(b[i+1])<<8));};
    auto u32=[&](std::size_t i){return std::uint32_t(u16(i))|(std::uint32_t(u16(i+2))<<16);};
    auto tag=u16(0),ch=u16(2),align=u16(12),bits=u16(14),extra=u16(16),valid=bits;
    const auto rate=u32(4),avg=u32(8);
    const bool six=allow_surround&&tag==0xfffe&&ch==6;
    if(b.size()<18u+extra||ch<1||(ch>2&&!six)||rate<44100||rate>192000)return false;
    if(tag==0xfffe){
        if(extra<22)return false;
        valid=u16(18);const auto mask=u32(20);
        if(six){if(mask!=0x3f&&mask!=0x60f)return false;}
        else if(mask!=0&&mask!=(ch==1?4u:3u))return false;
        constexpr std::array<std::uint8_t,12> tail{0,0,0x10,0,0x80,0,0,0xaa,0,0x38,0x9b,0x71};
        if(!std::equal(tail.begin(),tail.end(),b.begin()+28))return false;
        auto subtype=u32(24);if(subtype!=1&&subtype!=3)return false;tag=static_cast<std::uint16_t>(subtype);
    } else if(extra!=0)return false;
    if(tag==1){if((bits!=16&&bits!=24&&bits!=32)||(valid!=16&&valid!=24&&valid!=32)||valid>bits)return false;}
    else if(tag==3){if(bits!=32||valid!=32)return false;}
    else return false;
    if(align!=ch*(bits/8)||avg!=rate*align)return false;
    out={tag==1?SampleType::pcm_integer:SampleType::ieee_float,rate,ch,bits,valid,align,six?u32(20):0u};return true;
}
// Capture converter. Integer valid bits are left-aligned in the container, as specified by WAVEFORMATEXTENSIBLE.
// Requires a validated format and caller-owned buffers; rejects short buffers and never allocates.
inline bool decode_wave_pcm(const WaveFormat& f,std::span<const std::uint8_t> input,std::span<float> output,std::size_t frames,bool allow_surround=false) noexcept {
    if((f.channels!=1&&f.channels!=2&&!(allow_surround&&surround51(f)))||
        (f.channels!=6&&f.surround_mask)||f.rate<44100||f.rate>192000||
        (f.container_bits!=16&&f.container_bits!=24&&f.container_bits!=32)||f.frame_bytes!=f.channels*(f.container_bits/8)||
        (f.valid_bits!=16&&f.valid_bits!=24&&f.valid_bits!=32)||f.valid_bits>f.container_bits||
        (f.type!=SampleType::pcm_integer&&f.type!=SampleType::ieee_float)||
        (f.type==SampleType::ieee_float&&(f.container_bits!=32||f.valid_bits!=32))||
        frames>input.size()/f.frame_bytes||frames>output.size()/f.channels)return false;
    const unsigned bytes=f.container_bits/8;
    for(std::size_t i=0;i<frames*f.channels;++i){
        std::uint32_t u=0;for(unsigned j=0;j<bytes;++j)u|=std::uint32_t(input[i*bytes+j])<<(8*j);
        if(f.type==SampleType::ieee_float){float x=std::bit_cast<float>(u);output[i]=std::isfinite(x)?x:0.f;}
        else {const unsigned pad=f.container_bits-f.valid_bits;u>>=pad;const std::uint64_t sign=std::uint64_t{1}<<(f.valid_bits-1);const std::int64_t v=(u&sign)?std::int64_t(u)-std::int64_t(sign*2):std::int64_t(u);output[i]=static_cast<float>(double(v)/double(sign));}
    }
    return true;
}
}
