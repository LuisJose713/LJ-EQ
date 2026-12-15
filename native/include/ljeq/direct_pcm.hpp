#pragma once
#include <ljeq/wave_format.hpp>
#include <cstring>
namespace ljeq {
// Raw PCM transport for a single render clock. No float conversion, EQ,
// dither, gain or SRC. Caller owns source/output and lifetime. Integer only.
inline bool direct_pcm_format(const WaveFormat& f) noexcept {
    return f.type==SampleType::pcm_integer&&decode_wave_pcm(f,{}, {},0);
}
// Exact WAVEFORMATEXTENSIBLE descriptor, including 24-in-32 valid bits.
inline bool direct_pcm_descriptor(const WaveFormat& f,std::array<std::uint8_t,40>& out) noexcept {
    if(!direct_pcm_format(f))return false;
    std::array<std::uint8_t,40> b{};
    const auto put=[&](unsigned at,std::uint32_t v,unsigned bytes){for(unsigned i=0;i<bytes;++i)b[at+i]=static_cast<std::uint8_t>(v>>(8*i));};
    put(0,0xfffe,2);put(2,f.channels,2);put(4,f.rate,4);
    put(8,f.rate*f.frame_bytes,4);put(12,f.frame_bytes,2);put(14,f.container_bits,2);
    put(16,22,2);put(18,f.valid_bits,2);put(20,f.channels==1?4u:3u,4);put(24,1,4);
    constexpr std::array<std::uint8_t,12> guid_tail{0,0,0x10,0,0x80,0,0,0xaa,0,0x38,0x9b,0x71};
    std::copy(guid_tail.begin(),guid_tail.end(),b.begin()+28);
    out=b;return true;
}
inline bool copy_direct_pcm(const WaveFormat& source,const WaveFormat& destination,
    std::span<const std::uint8_t> input,std::span<std::uint8_t> output,std::size_t frames) noexcept {
    if(source!=destination||!direct_pcm_format(source)||frames>input.size()/source.frame_bytes||frames>output.size()/source.frame_bytes)return false;
    const auto bytes=frames*source.frame_bytes;
    if(bytes)std::memmove(output.data(),input.data(),bytes);
    return true;
}
}
