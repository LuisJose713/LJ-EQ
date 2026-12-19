#pragma once
#include "live_route.hpp"
#include <ljeq/system_profile.hpp>
#include <filesystem>
#include <ljeq/effect_registry.hpp>
#include <ljeq/deployment_gate.hpp>
#include <ljeq/recovery_budget.hpp>

namespace studio_ui {
enum class EndpointEffect { unknown, absent, disabled, pre_mix, post_mix };
inline EndpointEffect endpoint_effect(const std::string& guid){
    if(!ljeq::endpoint_guid(guid))return EndpointEffect::unknown;
    const std::wstring key=L"SOFTWARE\\Microsoft\\Windows\\CurrentVersion\\MMDevices\\Audio\\Render\\"+
        std::wstring(guid.begin(),guid.end())+L"\\FxProperties";
    HKEY raw=nullptr;
    const auto opened=RegOpenKeyExW(HKEY_LOCAL_MACHINE,key.c_str(),0,KEY_QUERY_VALUE|KEY_WOW64_64KEY,&raw);
    if(opened!=ERROR_SUCCESS)return opened==ERROR_FILE_NOT_FOUND?EndpointEffect::absent:EndpointEffect::unknown;
    struct Close { HKEY h;~Close(){RegCloseKey(h);} } close{raw};
    DWORD disabled=0,bytes=sizeof(disabled);
    const auto flag=RegGetValueW(raw,nullptr,L"{1da5d803-d492-4edd-8c23-e0c0ffee7f0e},5",RRF_RT_REG_DWORD,nullptr,&disabled,&bytes);
    if(flag==ERROR_SUCCESS&&disabled)return EndpointEffect::disabled;
    bool pre=false,post=false,uncertain=flag!=ERROR_SUCCESS&&flag!=ERROR_FILE_NOT_FOUND;
    for(const auto slot:ljeq::effects::slots){
        const auto property=std::wstring(L"{d04e05a6-594b-4fb6-a80d-01af5eed7d1d},")+std::to_wstring(slot.id);
        // Bounded query; no driver property writes and no allocation based on a
        // registry-supplied byte count. Malformed/unreadable slots stay unknown.
        std::array<wchar_t,4096> values{};bytes=static_cast<DWORD>(sizeof(values));DWORD type=0;
        const auto status=RegQueryValueExW(raw,property.c_str(),nullptr,&type,reinterpret_cast<BYTE*>(values.data()),&bytes);
        if(status==ERROR_FILE_NOT_FOUND)continue;
        if(status!=ERROR_SUCCESS||type!=(slot.composite?REG_MULTI_SZ:REG_SZ)||bytes>sizeof(values)||bytes%sizeof(wchar_t)){uncertain=true;continue;}
        const auto valid=ljeq::effects::for_each(std::span(values).first(bytes/sizeof(wchar_t)),slot.composite,[&](std::wstring_view clsid){
            const auto server=std::wstring(L"CLSID\\")+std::wstring(clsid)+L"\\InprocServer32";
            wchar_t dll[2048]{};DWORD dll_bytes=sizeof(dll);
            // Machine registration only; HKCR merges per-user registrations.
            if(RegGetValueW(HKEY_LOCAL_MACHINE,(std::wstring(L"SOFTWARE\\Classes\\")+server).c_str(),nullptr,RRF_RT_REG_SZ|RRF_RT_REG_EXPAND_SZ|RRF_SUBKEY_WOW6464KEY,nullptr,dll,&dll_bytes)!=ERROR_SUCCESS){uncertain=true;return;}
            auto name=std::filesystem::path(dll).filename().wstring();
            for(auto& c:name)c=static_cast<wchar_t>(std::towlower(c));
            if(name!=L"equalizerapo.dll")return;
            if(slot.post_mix)post=true;else pre=true;
        });
        if(!valid)uncertain=true;
    }
    return post?EndpointEffect::post_mix:pre?EndpointEffect::pre_mix:uncertain?EndpointEffect::unknown:EndpointEffect::absent;
}
// Read separately from the external DLL discovery: native COM class
// references can exist without an HKLM Classes registration. Never infer
// absence from a failed DLL lookup or an unreadable FX property.
inline ljeq::deployment::NativePresence native_presence(const std::string& guid,bool* isolated=nullptr){
    using namespace ljeq::deployment;
    if(isolated)*isolated=false;
    if(!ljeq::endpoint_guid(guid))return NativePresence::unknown;
    const std::wstring key=L"SOFTWARE\\Microsoft\\Windows\\CurrentVersion\\MMDevices\\Audio\\Render\\"+
        std::wstring(guid.begin(),guid.end())+L"\\FxProperties";
    HKEY raw=nullptr;
    if(RegOpenKeyExW(HKEY_LOCAL_MACHINE,key.c_str(),0,KEY_QUERY_VALUE|KEY_WOW64_64KEY,&raw)!=ERROR_SUCCESS)
        return NativePresence::unknown;
    struct Close{HKEY h;~Close(){RegCloseKey(h);}} close{raw};
    MonitoredEffects inv;
    for(const auto slot:ljeq::effects::slots){
        const auto name=std::wstring(L"{d04e05a6-594b-4fb6-a80d-01af5eed7d1d},")+std::to_wstring(slot.id);
        std::array<wchar_t,4096> data{};DWORD type=0,bytes=sizeof(data);
        const auto rc=RegQueryValueExW(raw,name.c_str(),nullptr,&type,reinterpret_cast<BYTE*>(data.data()),&bytes);
        if(rc==ERROR_FILE_NOT_FOUND){inv.record(slot,SlotRead::absent);continue;}
        if(rc!=ERROR_SUCCESS||type!=(slot.composite?REG_MULTI_SZ:REG_SZ)||bytes>sizeof(data)||bytes%sizeof(wchar_t)){
            inv.record(slot,SlotRead::unknown);continue;
        }
        inv.record(slot,SlotRead::present,std::span(data).first(bytes/sizeof(wchar_t)));
    }
    if(isolated)*isolated=inv.isolated();
    return inv.presence();
}
struct DefaultReading {
    std::wstring id,name;
    std::string guid;
    unsigned rate=0,channels=0;
    HRESULT status=E_PENDING;
    bool cable=false,endpoint_ready=false;
    EndpointEffect effect=EndpointEffect::unknown;
    ljeq::deployment::NativePresence native=ljeq::deployment::NativePresence::unknown;
    bool isolated_native=false;
    ljeq::StudioSession::Reading audio{};
    void refresh_effects(){
        effect=endpoint_effect(guid);
        native=native_presence(guid,&isolated_native);
    }
    bool matches_render_guid() const noexcept {
        constexpr std::wstring_view prefix=L"{0.0.0.00000000}.";
        if(!ljeq::endpoint_guid(guid)||!id.starts_with(prefix)||id.size()!=prefix.size()+guid.size())return false;
        for(std::size_t i=0;i<guid.size();++i)
            if(ljeq::deployment::Inventory::lower(id[prefix.size()+i])!=ljeq::deployment::Inventory::lower(guid[i]))
                return false;
        return true;
    }
    // Optional loopback status is deliberately independent of playback.
    bool native_trial_possible() const noexcept {
        return endpoint_ready&&!cable&&matches_render_guid()&&
            ljeq::deployment::output_format(rate,channels).supported()&&
            native==ljeq::deployment::NativePresence::present&&isolated_native&&effect==EndpointEffect::absent;
    }
};
// Bind asynchronous diagnostics to the observed output, including changes
// that leave its Windows identifier intact. Do not copy live FFT data.
struct NativeScanBinding {
    std::wstring id;
    std::string guid;
    unsigned rate=0,channels=0;
    EndpointEffect effect=EndpointEffect::unknown;
    ljeq::deployment::NativePresence native=ljeq::deployment::NativePresence::unknown;
    bool ready=false,cable=false,isolated=false;
    NativeScanBinding()=default;
    explicit NativeScanBinding(const DefaultReading& m):
        id(m.id),guid(m.guid),rate(m.rate),channels(m.channels),effect(m.effect),native(m.native),
        ready(m.endpoint_ready),cable(m.cable),isolated(m.isolated_native){}
    bool matches(const DefaultReading& m) const noexcept {
        return !id.empty()&&id==m.id&&guid==m.guid&&rate==m.rate&&channels==m.channels&&
            effect==m.effect&&native==m.native&&ready==m.endpoint_ready&&cable==m.cable&&isolated==m.isolated_native;
    }
};
inline HRESULT default_render_id(IMMDeviceEnumerator* enumerator,std::wstring& id){
    live_detail::ComPtr<IMMDevice> endpoint;
    auto hr=enumerator->GetDefaultAudioEndpoint(eRender,eMultimedia,endpoint.GetAddressOf());
    if(hr!=S_OK||!endpoint)hr=enumerator->GetDefaultAudioEndpoint(eRender,eConsole,endpoint.ReleaseAndGetAddressOf());
    if(hr!=S_OK||!endpoint)return FAILED(hr)?hr:E_UNEXPECTED;
    LPWSTR raw=nullptr;hr=endpoint->GetId(&raw);
    std::unique_ptr<wchar_t,live_detail::TaskFree> value(raw);
    if(hr!=S_OK||!raw||!*raw)return FAILED(hr)?hr:E_UNEXPECTED;
    id=raw;return S_OK;
}
inline std::string playback_guid(IMMDevice* device){
    live_detail::ComPtr<IPropertyStore> properties;
    if(FAILED(device->OpenPropertyStore(STGM_READ,properties.GetAddressOf())))return {};
    PROPVARIANT value;PropVariantInit(&value);std::string result;
    if(SUCCEEDED(properties->GetValue(PKEY_AudioEndpoint_GUID,&value))&&value.vt==VT_LPWSTR&&value.pwszVal){
        GUID guid{};wchar_t canonical[40]{};
        if(SUCCEEDED(CLSIDFromString(value.pwszVal,&guid))&&StringFromGUID2(guid,canonical,40)==39)
            for(const wchar_t* p=canonical;*p;++p)result.push_back(static_cast<char>(*p));
    }
    PropVariantClear(&value);
    return result;
}
// A loopback client only reads the system mix. Audible filtering on this same
// device is performed in-place by the linked endpoint effect, never by replay.
class DefaultOutput {
    std::mutex mutex;
    DefaultReading latest;
    std::jthread worker;
    std::atomic<bool> active{false},analysis_enabled{true};
    void publish(const DefaultReading& value){std::lock_guard lock(mutex);latest=value;}
    HRESULT capture(IMMDeviceEnumerator* enumerator,DefaultReading& info,std::stop_token token){
        using namespace live_detail;
        Stream stream;
        auto hr=inspect(enumerator,info.id.c_str(),eRender,stream);
        info.name=stream.info.name;
        if(!stream.device)return hr;
        info.guid=playback_guid(stream.device.Get());
        if(info.guid.empty()&&info.id.size()>=38){
            const auto tail=std::wstring_view(info.id).substr(info.id.size()-38);
            // guid_text accepts only ASCII hexadecimal digits, braces and
            // hyphens. Explicit conversion is lossless after validation.
            if(ljeq::effects::guid_text(tail)){
                info.guid.reserve(tail.size());
                for(const wchar_t c:tail)info.guid.push_back(static_cast<char>(c));
            }
        }
        info.cable=known_virtual(info.name);
        info.refresh_effects();
        // Keep the actual channel count even when the loopback PCM parser
        // rejects the format. The editor must not assume an unsupported
        // multichannel device is stereo and publish split EQ to it.
        if(stream.format){info.rate=stream.format->nSamplesPerSec;info.channels=stream.format->nChannels;}
        if(FAILED(hr)||!stream.info.mix)return FAILED(hr)?hr:AUDCLNT_E_UNSUPPORTED_FORMAT;
        const auto format=*stream.info.mix;
        info.rate=format.rate;info.channels=format.channels;info.endpoint_ready=true;
        // The endpoint APO handles audible EQ independently of loopback.
        // While minimized, keep device/format/effect metadata current but
        // don't start a capture client, DSP analysis worker, FFT or loudness.
        if(!analysis_enabled.load(std::memory_order_acquire)){
            info.status=S_OK;info.audio={};publish(info);
            auto last_device=GetTickCount64(),last_effect=last_device;
            while(!token.stop_requested()&&!analysis_enabled.load(std::memory_order_acquire)){
                std::this_thread::sleep_for(std::chrono::milliseconds(100));
                const auto now=GetTickCount64();
                if(now-last_device>=500){
                    std::wstring current;
                    if(FAILED(default_render_id(enumerator,current))||current!=info.id)return S_FALSE;
                    last_device=now;
                }
                if(now-last_effect>=3000){
                    // Same-ID format and effect checks at a slower idle cadence.
                    Stream fresh;
                    const auto inspected=inspect(enumerator,info.id.c_str(),eRender,fresh);
                    if(FAILED(inspected)||!fresh.format||fresh.format->nSamplesPerSec!=info.rate||
                       fresh.format->nChannels!=info.channels)return S_FALSE;
                    info.refresh_effects();
                    publish(info);last_effect=now;
                }
            }
            return S_OK;
        }
        info.status=E_PENDING;publish(info);
        if(!stream.ready.value)return E_FAIL;
        hr=stream.client->Initialize(AUDCLNT_SHAREMODE_SHARED,AUDCLNT_STREAMFLAGS_LOOPBACK|AUDCLNT_STREAMFLAGS_EVENTCALLBACK,0,0,stream.format.get(),nullptr);
        if(FAILED(hr))return hr;
        hr=stream.client->SetEventHandle(stream.ready.value);if(FAILED(hr))return hr;
        ComPtr<IAudioCaptureClient> client;
        hr=stream.client->GetService(IID_PPV_ARGS(client.GetAddressOf()));if(FAILED(hr))return hr;
        ljeq_settings_v1 flat{};
        ljeq::StudioSession session;
        if(ljeq_defaults(&flat,sizeof(flat))!=LJEQ_OK||session.start(format.rate,format.channels,LJEQ_MAX_BLOCK_FRAMES,flat)!=LJEQ_OK)return E_FAIL;
        std::vector<float> pcm(std::size_t(LJEQ_MAX_BLOCK_FRAMES)*format.channels);
        hr=stream.start();if(FAILED(hr))return hr;
        info.status=S_OK;publish(info);
        auto last_check=GetTickCount64(),last_packet=last_check,last_publish=last_check,last_effect=last_check;
        bool gap=false,received_audio=false;
        while(!token.stop_requested()&&analysis_enabled.load(std::memory_order_acquire)){
            const auto event=WaitForSingleObject(stream.ready.value,100);
            if(event==WAIT_FAILED)return HRESULT_FROM_WIN32(GetLastError());
            const auto now=GetTickCount64();
            if(now-last_check>=400){
                std::wstring current;
                if(FAILED(default_render_id(enumerator,current))||current!=info.id)return S_FALSE;
                last_check=now;
            }
            if(now-last_effect>=3000){info.refresh_effects();last_effect=now;}
            if(event==WAIT_OBJECT_0)for(unsigned packet=0;packet<16;++packet){
                UINT32 available=0;hr=client->GetNextPacketSize(&available);
                if(FAILED(hr))return hr;
                if(!available)break;
                BYTE* data=nullptr;UINT32 frames=0;DWORD flags=0;
                hr=client->GetBuffer(&data,&frames,&flags,nullptr,nullptr);
                if(hr==AUDCLNT_S_BUFFER_EMPTY)break;
                if(FAILED(hr))return hr;
                const bool silent=(flags&AUDCLNT_BUFFERFLAGS_SILENT)!=0;
                if(received_audio&&(flags&AUDCLNT_BUFFERFLAGS_DATA_DISCONTINUITY))gap=true;
                bool ok=silent||data!=nullptr;
                for(unsigned at=0;ok&&at<frames;){
                    const auto n=std::min<unsigned>(frames-at,LJEQ_MAX_BLOCK_FRAMES);
                    auto samples=std::span<float>(pcm).first(std::size_t(n)*format.channels);
                    if(silent)std::fill(samples.begin(),samples.end(),0.f);
                    else ok=ljeq::decode_wave_pcm(format,{data+std::size_t(at)*format.frame_bytes,std::size_t(n)*format.frame_bytes},samples,n);
                    if(ok)ok=session.process(samples,samples,n).status>=0;
                    at+=n;
                }
                hr=client->ReleaseBuffer(frames);if(FAILED(hr)||!ok)return FAILED(hr)?hr:E_FAIL;
                if(frames){last_packet=now;received_audio=true;}
            }
            if(now-last_publish>=45){
                info.audio=now-last_packet>250?ljeq::StudioSession::Reading{}:session.read();
                if(gap)info.audio.analysis.loudness.flags&=~(LJEQ_LOUD_I_READY|LJEQ_LOUD_R_READY|LJEQ_LOUD_R_60S);
                publish(info);last_publish=now;
            }
        }
        return S_OK;
    }
    void run(std::stop_token token){
        live_detail::Apartment apartment;
        live_detail::ComPtr<IMMDeviceEnumerator> enumerator;
        DefaultReading setup;
        setup.status=FAILED(apartment.hr)?apartment.hr:CoCreateInstance(__uuidof(MMDeviceEnumerator),nullptr,CLSCTX_ALL,IID_PPV_ARGS(enumerator.GetAddressOf()));
        if(setup.status!=S_OK||!enumerator){if(SUCCEEDED(setup.status))setup.status=E_UNEXPECTED;publish(setup);return;}
        ljeq::MonitorRetry retry;
        while(!token.stop_requested()){
            const auto started=GetTickCount64();
            DefaultReading current;
            auto hr=default_render_id(enumerator.Get(),current.id);
            if(SUCCEEDED(hr))hr=capture(enumerator.Get(),current,token);
            if(token.stop_requested())break;
            // A failed capture may still describe a usable endpoint, but
            // never publish its inventory after the default device changed.
            if(hr!=S_FALSE&&!current.id.empty()){
                std::wstring actual;
                if(default_render_id(enumerator.Get(),actual)!=S_OK||actual!=current.id)hr=S_FALSE;
            }
            if(hr==S_FALSE)current={};
            current.audio={};current.status=hr==S_FALSE?E_PENDING:hr;
            publish(current);
            // Retain the adaptive recovery budget without re-opening a
            // healthy render stream at every effect-inventory poll.
            const auto delay=retry.delay_ms(FAILED(hr),hr==S_OK,GetTickCount64()-started);
            for(unsigned remaining=delay;remaining&&!token.stop_requested();){
                const auto slice=std::min(remaining,50u);
                std::this_thread::sleep_for(std::chrono::milliseconds(slice));remaining-=slice;
            }
        }
    }
public:
    ~DefaultOutput(){stop();}
    bool cable_default(){std::lock_guard lock(mutex);return latest.cable;}
    bool start(){
        if(active.load(std::memory_order_acquire))return true;
        if(worker.joinable())worker.join();
        active.store(true,std::memory_order_release);
        try{worker=std::jthread([this](std::stop_token t){try{run(t);}catch(...){DefaultReading failed;failed.status=E_FAIL;publish(failed);}active.store(false,std::memory_order_release);});}
        catch(const std::system_error&){active.store(false,std::memory_order_release);return false;}
        return true;
    }
    void stop(){if(worker.joinable()){worker.request_stop();worker.join();}publish({});}
    void set_analysis_enabled(bool enabled)noexcept{analysis_enabled.store(enabled,std::memory_order_release);}
    bool running()const noexcept{return active.load(std::memory_order_acquire);}
    DefaultReading read(){std::lock_guard lock(mutex);return latest;}
};
}
