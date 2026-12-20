#pragma once
#include <ljeq/api.h>
#include <ljeq/spatial_room.hpp>
#include <ljeq/surround_capture.hpp>
#include <ljeq/audio_fifo.hpp>
#include <ljeq/wave_format.hpp>
#include <limits>
#include <type_traits>
#include <ljeq/drift_resampler.hpp>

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
// Fixed-clock mode: one capture producer and one render consumer.
// Adaptive mode: one worker owns both push and pull; do not call concurrently.
// Engine and any capture adapter must outlive the bridge. Both formats use
// the same nominal rate. Only the capture adapter can change channel count.
// All storage is reserved at construction; call with bounded packet lengths.
template<std::size_t Channels, bool Adaptive=false>
class StreamBridge {
    static_assert(Channels==1||Channels==2);
    using AdaptiveFifo=DriftResampler<Channels,16384,true>;
    std::conditional_t<Adaptive,AdaptiveFifo,AudioFifo<16384,Channels>> fifo;
    std::array<float,LJEQ_MAX_BLOCK_FRAMES*Channels> capture{},render{};
    ljeq_engine* engine;
    WaveFormat in,out;
    bool valid;
    // Optional capture-side adapter, owned by the worker for the stream lifetime.
    SurroundCapture* surround=nullptr;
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
    StreamBridge(ljeq_engine* e,WaveFormat input,WaveFormat output,std::size_t target) requires Adaptive:fifo(target),engine(e),in(input),out(output),valid(compatible(e,in,out)){}
    StreamBridge(ljeq_engine* e,WaveFormat input,WaveFormat output,std::size_t target,SurroundCapture* adapter)
        requires Adaptive:StreamBridge(e,input,output,target){
        if(adapter){
            valid=Channels==2&&adapter->accepts(input)&&input.rate==output.rate&&
                compatible(e,output,output);
            if(valid)surround=adapter;
        }
    }
    // The capture packet can be late while render drains its own buffer.
    // Bound the reserve to 20..60 ms plus FIR history, and never exceed
    // half the ring. Capacities are in stream frames, after WASAPI setup.
    static constexpr std::size_t live_target(unsigned rate,unsigned input_frames,unsigned output_frames) noexcept requires Adaptive {
        const auto buffered=std::size_t(input_frames)+output_frames;
        const auto usable=std::clamp<std::size_t>(buffered,rate/50,rate*3/50);
        return std::min(AdaptiveFifo::max_target,AdaptiveFifo::required_input(usable));
    }
    bool ready() const noexcept {return valid;}
    // Silent WASAPI packets may have a null data pointer; do not read it.
    bool push(std::span<const std::uint8_t> bytes,std::size_t frames,bool silent=false,RoomMix mix={}) noexcept {
        if(!valid||frames>LJEQ_MAX_BLOCK_FRAMES)return false;
        if(surround){
            if(!surround->render(bytes,capture,frames,silent,mix))return false;
        }else if(silent)std::fill_n(capture.data(),frames*Channels,0.f);
        else if(!decode_wave_pcm(in,bytes,capture,frames))return false;
        if constexpr(Adaptive)return fifo.push(capture,frames)==frames;
        else return fifo.push(capture.data(),frames)==frames;
    }
    // A shortage leaves the missing output frames exactly zero, not filter history.
    int32_t pull(std::span<std::uint8_t> bytes,std::size_t frames,
                 SpatialRoom* spatial=nullptr,RoomMix mix={}) noexcept {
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
        if constexpr(Channels==2){
            if(spatial){
                // The discrete adapter has already applied both ear delays.
                if(surround)mix.front=mix.rear=0;
                spatial->process(render.data(),received,mix);
                if(received<frames)spatial->reset();
            }
        }
        const auto status=received?ljeq_process(engine,render.data(),static_cast<uint32_t>(received)):LJEQ_OK;
        if(status<0){std::fill_n(render.data(),frames*Channels,0.f);}
        if(!encode_wave_pcm(out,render,bytes,frames))return LJEQ_INVALID;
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
