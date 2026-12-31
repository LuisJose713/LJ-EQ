#pragma once
#include <ljeq/direct_effect.hpp>
#include <ljeq/wave_format.hpp>
#include <array>
namespace ljeq {
enum class BufferState { invalid, valid, silent };
struct HostConnection { WaveFormat format; uint32_t max_frames; };
struct HostPacket { float* data; uint32_t frames; BufferState state; };
// One input/output, float32, identical rates/channels, no conversion. The host
// guarantees pointer alignment and allocation according to locked descriptors.
// A failed negotiation never changes a previously locked instance.
class EffectHost {
    DirectEffect effect;
    uint32_t channels=0,input_max=0,output_max=0;
    static bool supported(const WaveFormat& f) noexcept {
        return f.type==SampleType::ieee_float&&decode_wave_pcm(f,{}, {},0);
    }
public:
    static bool compatible(const HostConnection& a,const HostConnection& b) noexcept {
        return supported(a.format)&&supported(b.format)&&a.format.rate==b.format.rate&&a.format.channels==b.format.channels&&a.max_frames>0&&a.max_frames<=LJEQ_MAX_BLOCK_FRAMES&&b.max_frames>=a.max_frames&&b.max_frames<=LJEQ_MAX_BLOCK_FRAMES;
    }
    int32_t lock(const HostConnection& a,const HostConnection& b,const ljeq_settings_v1& s) noexcept {
        if(channels)return LJEQ_BUSY;
        if(!compatible(a,b))return LJEQ_INVALID;
        auto rc=effect.lock(a.format.rate,a.format.channels,a.max_frames,s);
        if(rc==LJEQ_OK){channels=a.format.channels;input_max=a.max_frames;output_max=b.max_frames;}
        return rc;
    }
    int32_t lock_split(const HostConnection& a,const HostConnection& b,uint32_t domain,const ljeq_settings_v1& first,const ljeq_settings_v1& second) noexcept {
        if(channels)return LJEQ_BUSY;
        if(!compatible(a,b)||a.format.channels!=2)return LJEQ_INVALID;
        const auto rc=effect.lock_split(a.format.rate,a.max_frames,domain,first,second);
        if(rc==LJEQ_OK){channels=2;input_max=a.max_frames;output_max=b.max_frames;}
        return rc;
    }
    void unlock() noexcept {effect.unlock();channels=input_max=output_max=0;}
    int32_t reset() noexcept {return effect.reset();}
    int32_t configure_dynamic_band(uint32_t slot,const ljeq_dynamic_band_v1& band) noexcept {return effect.configure_dynamic_band(slot,band);}
    int32_t submit_dynamic_band(uint32_t slot,const ljeq_dynamic_band_v1& band) noexcept {return effect.submit_dynamic_band(slot,band);}
    int32_t configure_limiter(uint32_t enabled,double ceiling,double release) noexcept {return effect.configure_limiter(enabled,ceiling,release);}
    int32_t configure_lookahead(double ceiling,double release,double delay) noexcept {return effect.configure_lookahead(ceiling,release,delay);}
    int32_t configure_intersample(double ceiling,double release) noexcept {return effect.configure_intersample(ceiling,release);}
    int32_t latency_frames(uint32_t& frames) const noexcept {return effect.latency_frames(frames);}
    int32_t meter(ljeq_meter_v2& out) noexcept {return effect.meter(out);}
    int32_t configure_peak_meter(uint32_t enabled) noexcept {return effect.configure_peak_meter(enabled);}
    int32_t meter(ljeq_meter_v3& out) noexcept {return effect.meter(out);}
    int32_t configure_spectrum(uint32_t size) noexcept {return effect.configure_spectrum(size);}
    int32_t spectrum_poll(ljeq_spectrum_v1& out) noexcept {return effect.spectrum_poll(out);}
    int32_t configure_loudness(uint32_t enabled) noexcept {return effect.configure_loudness(enabled);}
    int32_t loudness_poll(ljeq_loudness_v1& out) noexcept {return effect.loudness_poll(out);}
    int32_t enable_latest_control() noexcept {return effect.enable_latest_control();}
#if defined(LJEQ_STATIC_API)
    int32_t solo_native(unsigned slot,uint64_t base) noexcept {return effect.solo_native(slot,base);}
    int32_t monitor_native(uint64_t base,bool delta,unsigned cut) noexcept {return effect.monitor_native(base,delta,cut);}
    int32_t preview_native(const ljeq_settings_v1* curve,uint64_t base) noexcept {return effect.preview_native(curve,base);}
    int32_t bind_native(uint64_t revision,RoomMix room={}) noexcept {return effect.bind_native(revision,room);}
    int32_t submit_native(uint32_t domain,const ljeq_settings_v1& a,const ljeq_settings_v1& b,
                          const std::array<ljeq_dynamic_band_v1,LJEQ_DYNAMIC_SLOTS>& bands,uint64_t revision,RoomMix room={}) noexcept {
        return effect.submit_native(domain,a,b,bands,revision,room);
    }
#endif
    int32_t submit(const ljeq_settings_v1& s,uint64_t revision=0) noexcept {return effect.submit(s,revision);}
    int32_t submit_split(uint32_t domain,const ljeq_settings_v1& first,const ljeq_settings_v1& second,uint64_t revision=0) noexcept {return effect.submit_split(domain,first,second,revision);}
    int32_t processed_revision(uint64_t& revision) const noexcept{return effect.processed_revision(revision);}
    // Input/output property objects may be the same. Snapshot before writing.
    // Invalid or oversized input yields invalid output with zero valid frames.
    // Silent input is allowed to have a null pointer. Output must have storage.
    int32_t process(HostPacket input,HostPacket& output) noexcept {
        output.frames=0;output.state=BufferState::invalid;
        if(!channels||input.frames>input_max||input.frames>output_max||
           (input.state!=BufferState::valid&&input.state!=BufferState::silent)||
           (input.frames&&(!output.data||(input.state==BufferState::valid&&!input.data))))return LJEQ_INVALID;
        const auto n=std::size_t(input.frames)*channels;
        if(!n){output.state=BufferState::silent;return LJEQ_OK;}
        const auto source=input.state==BufferState::silent?std::span<const float>{}:std::span<const float>{input.data,n};
        const auto r=effect.process(source,{output.data,n},input.frames,input.state==BufferState::silent);
        if(r.status<0)return r.status;
        output.frames=input.frames;output.state=r.silent?BufferState::silent:BufferState::valid;return r.status;
    }
};
}
