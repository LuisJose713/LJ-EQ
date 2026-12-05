#pragma once
#include "live_route.hpp"
#include <ljeq/system_profile.hpp>

namespace studio_ui {
struct DefaultReading {
    std::wstring id,name;
    std::string guid;
    unsigned rate=0,channels=0;
    HRESULT status=E_PENDING;
    bool cable=false;
    ljeq::StudioSession::Reading audio{};
};
inline HRESULT default_render_id(IMMDeviceEnumerator* enumerator,std::wstring& id){
    live_detail::ComPtr<IMMDevice> endpoint;
    auto hr=enumerator->GetDefaultAudioEndpoint(eRender,eConsole,endpoint.GetAddressOf());
    if(FAILED(hr))return hr;
    LPWSTR raw=nullptr;hr=endpoint->GetId(&raw);
    std::unique_ptr<wchar_t,live_detail::TaskFree> value(raw);
    if(FAILED(hr)||!raw)return FAILED(hr)?hr:E_FAIL;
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
    PropVariantClear(&value);return result;
}
// A loopback client only reads the system mix. Audible filtering on this same
// device is performed in-place by the linked endpoint effect, never by replay.
class DefaultOutput {
    std::mutex mutex;
    DefaultReading latest;
    std::jthread worker;
    void publish(const DefaultReading& value){std::lock_guard lock(mutex);latest=value;}
    HRESULT capture(IMMDeviceEnumerator* enumerator,DefaultReading& info,std::stop_token token){
        using namespace live_detail;
        Stream stream;
        auto hr=inspect(enumerator,info.id.c_str(),eRender,stream);
        info.name=stream.info.name;
        if(!stream.device)return hr;
        info.guid=playback_guid(stream.device.Get());
        info.cable=known_virtual(info.name);
        if(FAILED(hr)||!stream.info.mix)return FAILED(hr)?hr:AUDCLNT_E_UNSUPPORTED_FORMAT;
        const auto format=*stream.info.mix;
        info.rate=format.rate;info.channels=format.channels;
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
        auto last_check=GetTickCount64(),last_packet=last_check,last_publish=last_check;
        bool gap=false,received_audio=false;
        while(!token.stop_requested()){
            const auto event=WaitForSingleObject(stream.ready.value,100);
            if(event==WAIT_FAILED)return HRESULT_FROM_WIN32(GetLastError());
            const auto now=GetTickCount64();
            if(now-last_check>=400){
                std::wstring current;
                if(FAILED(default_render_id(enumerator,current))||current!=info.id)return S_FALSE;
                last_check=now;
            }
            if(event==WAIT_OBJECT_0)for(unsigned packet=0;packet<16;++packet){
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
        if(FAILED(setup.status)){publish(setup);return;}
        while(!token.stop_requested()){
            DefaultReading current;
            auto hr=default_render_id(enumerator.Get(),current.id);
            if(SUCCEEDED(hr))hr=capture(enumerator.Get(),current,token);
            if(token.stop_requested())break;
            current.audio={};current.status=hr==S_FALSE?E_PENDING:hr;
            publish(current);
            if(hr!=S_FALSE)for(unsigned i=0;i<10&&!token.stop_requested();++i)std::this_thread::sleep_for(std::chrono::milliseconds(100));
        }
    }
public:
    ~DefaultOutput(){stop();}
    bool start(){
        if(worker.joinable())return true;
        try{worker=std::jthread([this](std::stop_token t){try{run(t);}catch(...){DefaultReading failed;failed.status=E_FAIL;publish(failed);}});}
        catch(const std::system_error&){return false;}
        return true;
    }
    void stop(){if(worker.joinable()){worker.request_stop();worker.join();}publish({});}
    bool running()const noexcept{return worker.joinable();}
    DefaultReading read(){std::lock_guard lock(mutex);return latest;}
};
}
