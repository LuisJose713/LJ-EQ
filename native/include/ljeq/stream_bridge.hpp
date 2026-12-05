#pragma once
#include <ljeq/api.h>
#include <ljeq/audio_fifo.hpp>
#include <ljeq/wave_format.hpp>
#include <limits>

namespace ljeq {
// Render converter: saturate to the destination format, valid bits left aligned.
// No dither yet. Call with a format returned by parse_wave_format.
inline bool encode_wave_pcm(const WaveFormat& f,std::span<const float> input,std::span<std::uint8_t> output,std::size_t frames) noexcept {
    if(!decode_wave_pcm(f,{}, {},0)||frames>input.size()/f.channels||frames>output.size()/f.frame_bytes)return false;
    const unsigned bytes=f.container_bits/8;
    for(std::size_t i=0;i<frames*f.channels;++i){
        double x=std::isfinite(input[i])?std::clamp(double(input[i]),-1.,1.):0.;
        std::uint32_t u;
        if(f.type==SampleType::ieee_float)u=std::bit_cast<std::uint32_t>(static_cast<float>(x));
        else {
            const auto scale=std::int64_t{1}<<(f.valid_bits-1);
            const auto v=std::clamp<std::int64_t>(std::llround(x*scale),-scale,scale-1);
            u=static_cast<std::uint32_t>(v)<<(f.container_bits-f.valid_bits);
        }
        for(unsigned j=0;j<bytes;++j)output[i*bytes+j]=static_cast<std::uint8_t>(u>>(8*j));
    }
    return true;
}
// Single capture producer and single render consumer. Engine must outlive this bridge.
// Capture and render formats have the same sample rate and channel count; no resampler.
// All storage is reserved at construction; call with bounded packet lengths.
template<std::size_t Channels>
class StreamBridge {
    static_assert(Channels==1||Channels==2);
    AudioFifo<16384,Channels> fifo;
    std::array<float,LJEQ_MAX_BLOCK_FRAMES*Channels> capture{},render{};
    ljeq_engine* engine;
    WaveFormat in,out;
    bool valid;
public:
    StreamBridge(ljeq_engine* e,WaveFormat input,WaveFormat output) noexcept:engine(e),in(input),out(output),valid(e&&in.channels==Channels&&out.channels==Channels&&in.rate==out.rate&&decode_wave_pcm(in,{}, {},0)&&decode_wave_pcm(out,{}, {},0)){}
    bool ready() const noexcept {return valid;}
    // Silent WASAPI packets may have a null data pointer; do not read it.
    bool push(std::span<const std::uint8_t> bytes,std::size_t frames,bool silent=false) noexcept {
        if(!valid||frames>LJEQ_MAX_BLOCK_FRAMES)return false;
        if(silent)std::fill_n(capture.data(),frames*Channels,0.f);
        else if(!decode_wave_pcm(in,bytes,capture,frames))return false;
        return fifo.push(capture.data(),frames)==frames;
    }
    // A shortage leaves the missing output frames exactly zero, not filter history.
    int32_t pull(std::span<std::uint8_t> bytes,std::size_t frames) noexcept {
        if(!valid||frames>LJEQ_MAX_BLOCK_FRAMES||frames>bytes.size()/out.frame_bytes)return LJEQ_INVALID;
        const auto received=fifo.render(render.data(),frames);
        const auto status=received?ljeq_process(engine,render.data(),static_cast<uint32_t>(received)):LJEQ_OK;
        if(status<0){std::fill_n(render.data(),frames*Channels,0.f);}
        if(!encode_wave_pcm(out,render,bytes,frames))return LJEQ_INVALID;
        return status;
    }
    auto stats() const noexcept {return fifo.stats();}
};
}
