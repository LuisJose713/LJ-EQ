#pragma once
#include <ljeq/api.h>
#include <ljeq/audio_fifo.hpp>
#include <ljeq/wave_format.hpp>
#include <limits>
#include <type_traits>
#include <ljeq/drift_resampler.hpp>

namespace ljeq {
// Optional triangular PDF dither in units of the destination LSB.
// Independent deterministic per-channel generators, owned by render only.
// No allocation, locks or noise shaping. Enable only on final 16/24-bit PCM.
class PcmDither {
    std::array<uint32_t,2> state{0x9e3779b9u,0x243f6a88u};
    double uniform(unsigned ch) noexcept {
        auto& x=state[ch];x^=x<<13;x^=x>>17;x^=x<<5;
        return double(x)/4294967296.;
    }
public:
    double next(unsigned ch) noexcept {const double a=uniform(ch);return a-uniform(ch);}
};
inline bool dither_supported(const WaveFormat& f) noexcept {
    return f.type==SampleType::pcm_integer&&(f.valid_bits==16||f.valid_bits==24);
}
// Render converter: saturate to the destination format, valid bits left aligned.
// Dither only actual processed samples, never a transport underrun.
inline bool encode_wave_pcm(const WaveFormat& f,std::span<const float> input,std::span<std::uint8_t> output,std::size_t frames,PcmDither* dither=nullptr,std::size_t dither_frames=0) noexcept {
    if(!decode_wave_pcm(f,{}, {},0)||frames>input.size()/f.channels||frames>output.size()/f.frame_bytes)return false;
    const unsigned bytes=f.container_bits/8;
    for(std::size_t i=0;i<frames*f.channels;++i){
        double x=std::isfinite(input[i])?std::clamp(double(input[i]),-1.,1.):0.;
        std::uint32_t u;
        if(f.type==SampleType::ieee_float)u=std::bit_cast<std::uint32_t>(static_cast<float>(x));
        else {
            const auto scale=std::int64_t{1}<<(f.valid_bits-1);
            const double noise=dither&&dither_supported(f)&&i/f.channels<dither_frames&&std::isfinite(input[i])?dither->next(static_cast<unsigned>(i%f.channels)):0.;
            const auto v=std::clamp<std::int64_t>(std::llround(x*scale+noise),-scale,scale-1);
            u=static_cast<std::uint32_t>(v)<<(f.container_bits-f.valid_bits);
        }
        for(unsigned j=0;j<bytes;++j)output[i*bytes+j]=static_cast<std::uint8_t>(u>>(8*j));
    }
    return true;
}
// Fixed-clock mode: one capture producer and one render consumer.
// Adaptive mode: one worker owns both push and pull; do not call concurrently.
// Engine must outlive this bridge. Both formats use the same nominal rate and channels.
// All storage is reserved at construction; call with bounded packet lengths.
template<std::size_t Channels, bool Adaptive=false>
class StreamBridge {
    static_assert(Channels==1||Channels==2);
    std::conditional_t<Adaptive,DriftResampler<Channels>,AudioFifo<16384,Channels>> fifo;
    std::array<float,LJEQ_MAX_BLOCK_FRAMES*Channels> capture{},render{};
    ljeq_engine* engine;
    WaveFormat in,out;
    bool valid;
    bool apply_dither=false;
    PcmDither dither;
    bool started=false;
    std::uint64_t startup_silence=0;
    static bool compatible(ljeq_engine* e,const WaveFormat& in,const WaveFormat& out) noexcept {
        // ljeq_process consumes frames * engine channels, while the storage
        // here is sized for Channels. Validate all three participants once.
        return in.channels==Channels&&out.channels==Channels&&in.rate==out.rate&&
            ljeq_check_format(e,in.rate,in.channels)==LJEQ_OK&&
            decode_wave_pcm(in,{}, {},0)&&decode_wave_pcm(out,{}, {},0);
    }
public:
    StreamBridge(ljeq_engine* e,WaveFormat input,WaveFormat output) noexcept requires (!Adaptive):engine(e),in(input),out(output),valid(compatible(e,in,out)){}
    StreamBridge(ljeq_engine* e,WaveFormat input,WaveFormat output,std::size_t target,bool enable_dither=false) requires Adaptive:fifo(target),engine(e),in(input),out(output),valid(compatible(e,in,out)&&(!enable_dither||dither_supported(out))),apply_dither(enable_dither){}
    bool ready() const noexcept {return valid;}
    // Silent WASAPI packets may have a null data pointer; do not read it.
    bool push(std::span<const std::uint8_t> bytes,std::size_t frames,bool silent=false) noexcept {
        if(!valid||frames>LJEQ_MAX_BLOCK_FRAMES)return false;
        if(silent)std::fill_n(capture.data(),frames*Channels,0.f);
        else if(!decode_wave_pcm(in,bytes,capture,frames))return false;
        if constexpr(Adaptive)return fifo.push(capture,frames)==frames;
        else return fifo.push(capture.data(),frames)==frames;
    }
    // A shortage leaves the missing output frames exactly zero, not filter history.
    int32_t pull(std::span<std::uint8_t> bytes,std::size_t frames) noexcept {
        if(!valid||frames>LJEQ_MAX_BLOCK_FRAMES||frames>bytes.size()/out.frame_bytes)return LJEQ_INVALID;
        std::size_t received;
        if constexpr(Adaptive){
            received=fifo.render(render,frames);
            // Initial buffering is expected. Rebuffering after any PCM has
            // been processed is a real gap, including the refill silence.
            if(received)started=true;
            if(!started)startup_silence+=frames;
        }
        else received=fifo.render(render.data(),frames);
        const auto status=received?ljeq_process(engine,render.data(),static_cast<uint32_t>(received)):LJEQ_OK;
        if(status<0){std::fill_n(render.data(),frames*Channels,0.f);}
        if(!encode_wave_pcm(out,render,bytes,frames,apply_dither?&dither:nullptr,status<0?0:received))return LJEQ_INVALID;
        return status;
    }
    // Raw FIFO statistics include the initial silence. Use playback_stats
    // for both the watchdog and the UI so they agree on genuine underruns.
    auto stats() const noexcept {return fifo.stats();}
    auto playback_stats() const noexcept requires Adaptive {
        auto result=fifo.stats();
        result.missing_frames-=startup_silence;
        return result;
    }
};
}
