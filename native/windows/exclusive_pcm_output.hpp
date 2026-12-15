#pragma once
#include <windows.h>
#include <mmdeviceapi.h>
#include <audioclient.h>
#include <mmreg.h>
#include <wrl/client.h>
#include <ljeq/direct_pcm.hpp>
#include <stop_token>
#include <limits>

namespace studio_ui {
// Opt-in infrastructure only. No device is opened by construction; no
// application/UI integration yet. All calls and destruction on one COM owner
// thread. Caller supplies already-decoded integer PCM at the original rate.
// Open never falls back to shared mode or another endpoint/format.
class ExclusivePcmOutput {
    using Client=Microsoft::WRL::ComPtr<IAudioClient>;
    Microsoft::WRL::ComPtr<IAudioRenderClient> render;
    Client client;
    HANDLE ready=nullptr,cancel=nullptr;
    ljeq::WaveFormat format{};
    UINT32 capacity=0;
    bool primed=false,running=false;
    void close() noexcept {
        if(running&&client)client->Stop();
        running=primed=false;capacity=0;render.Reset();client.Reset();
        if(ready){CloseHandle(ready);ready=nullptr;}
        if(cancel){CloseHandle(cancel);cancel=nullptr;}
    }
    HRESULT fail(HRESULT hr) noexcept {close();return hr;}
public:
    ExclusivePcmOutput()=default;
    ExclusivePcmOutput(const ExclusivePcmOutput&)=delete;
    ExclusivePcmOutput& operator=(const ExclusivePcmOutput&)=delete;
    ~ExclusivePcmOutput(){close();}
    // Endpoint is explicit and must be the caller-confirmed physical output.
    // This method reserves the endpoint but emits no audio until start().
    HRESULT open(IMMDevice* endpoint,const ljeq::WaveFormat& source,bool confirmed) noexcept {
        if(client||!endpoint||!confirmed)return E_INVALIDARG;
        std::array<std::uint8_t,40> bytes{};
        if(!ljeq::direct_pcm_descriptor(source,bytes))return E_INVALIDARG;
        WAVEFORMATEXTENSIBLE descriptor{};
        static_assert(sizeof(WAVEFORMATEXTENSIBLE)==40);
        std::memcpy(&descriptor,bytes.data(),bytes.size());
        Microsoft::WRL::ComPtr<IMMEndpoint> direction;
        HRESULT hr=endpoint->QueryInterface(IID_PPV_ARGS(direction.GetAddressOf()));if(FAILED(hr))return hr;
        EDataFlow flow=eAll;hr=direction->GetDataFlow(&flow);if(FAILED(hr))return hr;
        DWORD state=0;hr=endpoint->GetState(&state);if(FAILED(hr))return hr;
        if(flow!=eRender||state!=DEVICE_STATE_ACTIVE)return E_INVALIDARG;
        const auto activate=[&]() noexcept {
            return endpoint->Activate(__uuidof(IAudioClient),CLSCTX_ALL,nullptr,reinterpret_cast<void**>(client.GetAddressOf()));
        };
        hr=activate();if(FAILED(hr))return fail(hr);
        const auto exact=[&]() noexcept {return client->IsFormatSupported(AUDCLNT_SHAREMODE_EXCLUSIVE,&descriptor.Format,nullptr);};
        hr=exact();if(hr!=S_OK)return fail(FAILED(hr)?hr:AUDCLNT_E_UNSUPPORTED_FORMAT);
        REFERENCE_TIME period=0;hr=client->GetDevicePeriod(&period,nullptr);if(FAILED(hr))return fail(hr);
        if(period<=0)return fail(E_FAIL);
        const auto initialize=[&]() noexcept {
            return client->Initialize(AUDCLNT_SHAREMODE_EXCLUSIVE,AUDCLNT_STREAMFLAGS_EVENTCALLBACK,period,period,&descriptor.Format,nullptr);
        };
        hr=initialize();
        if(hr==AUDCLNT_E_BUFFER_SIZE_NOT_ALIGNED){
            UINT32 aligned=0;hr=client->GetBufferSize(&aligned);if(FAILED(hr))return fail(hr);
            if(!aligned)return fail(E_FAIL);
            period=static_cast<REFERENCE_TIME>((uint64_t(aligned)*10000000u+source.rate/2)/source.rate);
            client.Reset();hr=activate();if(FAILED(hr))return fail(hr);
            hr=exact();if(hr!=S_OK)return fail(FAILED(hr)?hr:AUDCLNT_E_UNSUPPORTED_FORMAT);
            hr=initialize();
        }
        if(FAILED(hr))return fail(hr);
        hr=client->GetBufferSize(&capacity);if(FAILED(hr))return fail(hr);
        if(!capacity||capacity>source.rate)return fail(E_INVALIDARG);
        ready=CreateEventW(nullptr,FALSE,FALSE,nullptr);
        if(!ready)return fail(HRESULT_FROM_WIN32(GetLastError()));
        cancel=CreateEventW(nullptr,TRUE,FALSE,nullptr);
        if(!cancel)return fail(HRESULT_FROM_WIN32(GetLastError()));
        hr=client->SetEventHandle(ready);if(FAILED(hr))return fail(hr);
        hr=client->GetService(IID_PPV_ARGS(render.GetAddressOf()));if(FAILED(hr))return fail(hr);
        format=source;return S_OK;
    }
    UINT32 packet_frames() const noexcept{return capacity;}
    // Caller must prime exactly one full packet before starting and then
    // submit one full packet per signaled event. No hidden zero padding,
    // partial packets, replay or conversion. Source pacing/EOF drain belongs
    // to the future player. On timeout/device loss caller must stop.
    HRESULT submit(std::span<const std::uint8_t> pcm,const ljeq::WaveFormat& source,std::stop_token stop={}) noexcept {
        if(!render||source!=format||pcm.size()!=std::size_t(capacity)*format.frame_bytes||(!running&&primed))return E_INVALIDARG;
        if(stop.stop_requested())return HRESULT_FROM_WIN32(ERROR_CANCELLED);
        if(running){
            if(!ResetEvent(cancel))return HRESULT_FROM_WIN32(GetLastError());
            std::stop_callback callback(stop,[h=cancel]() noexcept {SetEvent(h);});
            const HANDLE events[]{cancel,ready};
            const DWORD event=WaitForMultipleObjects(2,events,FALSE,2000);
            if(event==WAIT_FAILED)return HRESULT_FROM_WIN32(GetLastError());
            if(event==WAIT_OBJECT_0||stop.stop_requested())return HRESULT_FROM_WIN32(ERROR_CANCELLED);
            if(event==WAIT_TIMEOUT)return HRESULT_FROM_WIN32(ERROR_TIMEOUT);
            if(event!=WAIT_OBJECT_0+1)return E_FAIL;
        }
        if(stop.stop_requested())return HRESULT_FROM_WIN32(ERROR_CANCELLED);
        BYTE* buffer=nullptr;HRESULT hr=render->GetBuffer(capacity,&buffer);if(FAILED(hr))return hr;
        if(!buffer){render->ReleaseBuffer(capacity,AUDCLNT_BUFFERFLAGS_SILENT);return E_POINTER;}
        std::memcpy(buffer,pcm.data(),pcm.size());
        hr=render->ReleaseBuffer(capacity,0);
        if(SUCCEEDED(hr))primed=true;
        return hr;
    }
    HRESULT start() noexcept {
        if(!client||!primed||running)return E_INVALIDARG;
        const auto hr=client->Start();running=SUCCEEDED(hr);return hr;
    }
    // Stops and releases the exclusive endpoint. Reopen for next format.
    void stop() noexcept {close();}
};
}
