#pragma once
// SDK-facing composition helper, not a COM object or registered system effect.
// Build and test with the Windows SDK/WDK before any deployment.
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include <audioenginebaseapo.h>
#include <audiomediatype.h>
#include <ljeq/effect_host.hpp>

namespace ljeq::windows {
class ApoAdapter {
    EffectHost host;
public:
    static bool describe(const APO_CONNECTION_DESCRIPTOR* d,HostConnection& out) noexcept {
        if(!d||d->u32Signature!=APO_CONNECTION_DESCRIPTOR_SIGNATURE||!d->pFormat)return false;
        const auto* f=d->pFormat->GetAudioFormat();
        if(!f||f->cbSize>4096)return false;
        WaveFormat format{};
        if(!parse_wave_format({reinterpret_cast<const std::uint8_t*>(f),18u+f->cbSize},format))return false;
        out={format,d->u32MaxFrameCount};return true;
    }
private:
    static BufferState state(APO_BUFFER_FLAGS f) noexcept {
        if(f==BUFFER_VALID)return BufferState::valid;
        if(f==BUFFER_SILENT)return BufferState::silent;
        return BufferState::invalid;
    }
    static bool property(const APO_CONNECTION_PROPERTY* p) noexcept {
        return p&&p->u32Signature==APO_CONNECTION_PROPERTY_SIGNATURE;
    }
public:
    // Call only from the non-real-time lock/format negotiation path.
    HRESULT lock(UINT32 ni,APO_CONNECTION_DESCRIPTOR** in,UINT32 no,APO_CONNECTION_DESCRIPTOR** out,const ljeq_settings_v1& settings) noexcept {
        HostConnection a{},b{};
        if(ni!=1||no!=1||!in||!out||!describe(in[0],a)||!describe(out[0],b))return E_INVALIDARG;
        const auto rc=host.lock(a,b,settings);
        return rc==LJEQ_OK?S_OK:rc==LJEQ_NO_MEMORY?E_OUTOFMEMORY:rc==LJEQ_BUSY?HRESULT_FROM_WIN32(ERROR_BUSY):E_INVALIDARG;
    }
    HRESULT lock_split(UINT32 ni,APO_CONNECTION_DESCRIPTOR** in,UINT32 no,APO_CONNECTION_DESCRIPTOR** out,uint32_t domain,const ljeq_settings_v1& first,const ljeq_settings_v1& second) noexcept {
        HostConnection a{},b{};
        if(ni!=1||no!=1||!in||!out||!describe(in[0],a)||!describe(out[0],b))return E_INVALIDARG;
        const auto rc=host.lock_split(a,b,domain,first,second);
        return rc==LJEQ_OK?S_OK:rc==LJEQ_NO_MEMORY?E_OUTOFMEMORY:rc==LJEQ_BUSY?HRESULT_FROM_WIN32(ERROR_BUSY):E_INVALIDARG;
    }
    void unlock() noexcept {host.unlock();}
    int32_t reset() noexcept {return host.reset();}
    // Quiescent only, after a successful lock and before the first PCM block.
    int32_t configure_peak_guard(double ceiling,double release) noexcept {return host.configure_intersample(ceiling,release);}
    int32_t configure_dynamic(unsigned slot,const ljeq_dynamic_band_v1& band) noexcept {return host.configure_dynamic_band(slot,band);}
    // Live single-producer delivery: bounded queue, prepared coefficients.
    int32_t submit_dynamic(unsigned slot,const ljeq_dynamic_band_v1& band) noexcept {return host.submit_dynamic_band(slot,band);}
    int32_t latency_frames(uint32_t& frames) const noexcept {return host.latency_frames(frames);}
    int32_t enable_latest_control() noexcept {return host.enable_latest_control();}
#if defined(LJEQ_STATIC_API)
    int32_t bind_native(uint64_t revision) noexcept {return host.bind_native(revision);}
    int32_t submit_native(uint32_t domain,const ljeq_settings_v1& a,const ljeq_settings_v1& b,
                          const std::array<ljeq_dynamic_band_v1,LJEQ_DYNAMIC_SLOTS>& bands,uint64_t revision) noexcept {
        return host.submit_native(domain,a,b,bands,revision);
    }
#endif
    int32_t submit(const ljeq_settings_v1& settings,uint64_t revision=0) noexcept {return host.submit(settings,revision);}
    int32_t submit_split(uint32_t domain,const ljeq_settings_v1& first,const ljeq_settings_v1& second,uint64_t revision=0) noexcept {return host.submit_split(domain,first,second,revision);}
    int32_t processed_revision(uint64_t& revision) const noexcept{return host.processed_revision(revision);}
    // Called by future IAudioProcessingObjectRT::APOProcess. No COM calls,
    // heap allocation or I/O here. Only v1 property layout currently supported.
    void process(UINT32 ni,APO_CONNECTION_PROPERTY** in,UINT32 no,APO_CONNECTION_PROPERTY** out) noexcept {
        if(no!=1||!out||!property(out[0]))return;
        auto* destination=out[0];
        HostPacket a{nullptr,0,BufferState::invalid};
        if(ni==1&&in&&property(in[0])){
            const auto* p=in[0];
            a={reinterpret_cast<float*>(p->pBuffer),p->u32ValidFrameCount,state(p->u32BufferFlags)};
        }
        HostPacket b{reinterpret_cast<float*>(destination->pBuffer),0,BufferState::invalid};
        // The SDK guarantees buffer sizes; reject incorrectly aligned float pointers.
        if((a.state==BufferState::valid&&a.data&&reinterpret_cast<std::uintptr_t>(a.data)%alignof(float))||
           (b.data&&reinterpret_cast<std::uintptr_t>(b.data)%alignof(float)))a.state=BufferState::invalid;
        host.process(a,b);
        destination->u32ValidFrameCount=b.frames;
        destination->u32BufferFlags=b.state==BufferState::valid?BUFFER_VALID:b.state==BufferState::silent?BUFFER_SILENT:BUFFER_INVALID;
    }
};
}
