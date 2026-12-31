#pragma once
#include "apo_control_worker.hpp"
#include <ljeq/advanced_profile.hpp>
#include <ljeq/deployment_gate.hpp>
#include <audioclient.h>
#include <ljeq/wave_format.hpp>
// Studio-facing session adapter. No device mutation on start, and no
// authorization from registry presence or loopback meters alone.
// Lifecycle owner calls join only after the worker has stopped.
namespace ljeq::windows {
class StudioNativeRoute {
    std::wstring id;
    unsigned rate,channels;
    ApoControlWorker control;
    bool authorized=false;
    bool matches(std::wstring_view endpoint,unsigned hz,unsigned count) const noexcept {
        return endpoint==id&&hz==rate&&count==channels;
    }
public:
    StudioNativeRoute(std::wstring endpoint,unsigned hz,unsigned count):
        id(std::move(endpoint)),rate(hz),channels(count),control(id){}
    StudioNativeRoute(const StudioNativeRoute&)=delete;
    StudioNativeRoute& operator=(const StudioNativeRoute&)=delete;
    // The evidence must come from a verified deployment and actual playback
    // acceptance; never manufacture it from a successful COM registration.
    // The resolver must revalidate the authorized endpoint and mix format
    // on every call before returning a device. No production caller yet.
    bool start(const deployment::Inventory& inventory,const deployment::HandoffEvidence& evidence,
               bool consent,ApoControlWorker::Resolver resolver){
        if(authorized||id.empty()||id.size()>wire::endpoint_limit||
           rate<44100||rate>192000||(channels!=1&&channels!=2)||!consent||
           deployment::preferred_engine(inventory,evidence)!=deployment::Preference::ready_to_select_native)return false;
        authorized=control.start(std::move(resolver));
        return authorized;
    }
    // Real-device resolver for an independently authorized deployment.
    // The worker reopens the default multimedia render endpoint and checks
    // its identity and shared mix on every write, including retry attempts.
    // No route registration, effect changes or claims of audible processing.
    using EndpointGuard=std::function<HRESULT(std::wstring_view)>;
private:
    ApoControlWorker::Resolver default_resolver(EndpointGuard guard={}){
        return [endpoint=id,hz=rate,count=channels,guard=std::move(guard)](Microsoft::WRL::ComPtr<IMMDevice>& out)->HRESULT{
                out.Reset();
                // The inventory guard can be slow. Run it before resolving
                // the actual current endpoint, not after validating its mix.
                // Never hand back a still-active but no longer default device
                // merely because it was selected before the guard ran.
                if(guard){
                    const auto result=guard(endpoint);
                    if(result!=S_OK)return FAILED(result)?result:E_UNEXPECTED;
                }
                Microsoft::WRL::ComPtr<IMMDevice> candidate;
                auto hr=ApoControlWorker::resolve_default(candidate);
                if(hr!=S_OK||!candidate)return hr==S_OK?E_UNEXPECTED:require_complete(hr);
                struct TaskMemory{void* p;~TaskMemory(){CoTaskMemFree(p);}};
                LPWSTR raw_id=nullptr;
                hr=candidate->GetId(&raw_id);
                TaskMemory owned_id{raw_id};
                if(hr!=S_OK||!raw_id)return hr==S_OK?E_UNEXPECTED:require_complete(hr);
                // CAPX packets and the endpoint publisher bind exact code units.
                if(endpoint!=raw_id)
                    return HRESULT_FROM_WIN32(ERROR_DEVICE_NOT_CONNECTED);
                DWORD state=0;
                hr=candidate->GetState(&state);
                if(hr!=S_OK)return require_complete(hr);
                if(state!=DEVICE_STATE_ACTIVE)return HRESULT_FROM_WIN32(ERROR_DEVICE_NOT_CONNECTED);
                Microsoft::WRL::ComPtr<IAudioClient> audio;
                hr=candidate->Activate(__uuidof(IAudioClient),CLSCTX_ALL,nullptr,
                    reinterpret_cast<void**>(audio.GetAddressOf()));
                if(hr!=S_OK||!audio)return hr==S_OK?E_UNEXPECTED:require_complete(hr);
                WAVEFORMATEX* raw_format=nullptr;
                hr=audio->GetMixFormat(&raw_format);
                TaskMemory owned_format{raw_format};
                if(hr!=S_OK||!raw_format)return hr==S_OK?E_UNEXPECTED:require_complete(hr);
                ljeq::WaveFormat format{};
                if(raw_format->cbSize>4096||
                   !ljeq::parse_wave_format({reinterpret_cast<const uint8_t*>(raw_format),18u+raw_format->cbSize},format)||
                   format.type!=ljeq::SampleType::ieee_float||format.rate!=hz||format.channels!=count)
                    return AUDCLNT_E_UNSUPPORTED_FORMAT;
                // Mix negotiation may itself block. Check the default again
                // immediately before handing the verified endpoint to the
                // publisher. This reduces, but cannot eliminate, the race
                // between device changes and a COM write already underway.
                Microsoft::WRL::ComPtr<IMMDevice> current;
                hr=ApoControlWorker::resolve_default(current);
                if(hr!=S_OK||!current)return hr==S_OK?E_UNEXPECTED:require_complete(hr);
                LPWSTR current_id=nullptr;
                hr=current->GetId(&current_id);
                TaskMemory owned_current_id{current_id};
                if(hr!=S_OK||!current_id)return hr==S_OK?E_UNEXPECTED:require_complete(hr);
                if(endpoint!=current_id)return HRESULT_FROM_WIN32(ERROR_DEVICE_NOT_CONNECTED);
                DWORD current_state=0;
                hr=current->GetState(&current_state);
                if(hr!=S_OK)return require_complete(hr);
                if(current_state!=DEVICE_STATE_ACTIVE)return HRESULT_FROM_WIN32(ERROR_DEVICE_NOT_CONNECTED);
                out=std::move(candidate);
                return S_OK;
            };
    }
public:
    bool start_default(const deployment::Inventory& inventory,
                       const deployment::HandoffEvidence& evidence,bool consent){
        return start(inventory,evidence,consent,default_resolver());
    }
    // Explicit local lab only: never implies verified deployment or audio.
    // A strict read-only endpoint guard is mandatory on every store write.
    bool start_lab_default(bool consent,EndpointGuard guard){
        if(!consent||!guard||authorized||id.empty()||id.size()>wire::endpoint_limit||
           rate<44100||rate>192000||(channels!=1&&channels!=2))return false;
        authorized=control.start(default_resolver(std::move(guard)));
        return authorized;
    }
    bool observe(std::wstring_view endpoint,unsigned hz,unsigned count){
        if(!authorized)return false;
        if(matches(endpoint,hz,count)&&control.snapshot().running)return true;
        stop();return false;
    }
    // Studio's AdvancedProfile is the canonical L/R or M/S editor snapshot,
    // including the entire dynamic bank. Even an empty bank is explicit.
    bool submit(std::wstring_view endpoint,unsigned hz,unsigned count,const ljeq::AdvancedProfile& profile,RoomMix room={},bool bypass_effects=false){
        if(!observe(endpoint,hz,count))return false;
        return control.submit(rate,channels,profile.domain,profile.first,profile.second,profile.dynamic,room,bypass_effects);
    }
    bool preview(std::wstring_view endpoint,unsigned hz,unsigned count,uint64_t base,const ljeq_settings_v1* curve){
        return observe(endpoint,hz,count)&&control.preview(base,hz,count,curve);
    }
    bool solo(std::wstring_view endpoint,unsigned hz,unsigned count,uint64_t base,unsigned slot){
        return slot<LJEQ_MAX_BANDS&&observe(endpoint,hz,count)&&control.preview(base,hz,count,nullptr,slot);
    }
    bool listen(std::wstring_view endpoint,unsigned hz,unsigned count,uint64_t base,bool delta,double cut){
        return count==2&&std::isfinite(cut)&&cut>=0&&cut<=24&&observe(endpoint,hz,count)&&
            control.listen(base,hz,count,delta,static_cast<unsigned>(std::lround(cut*100)));
    }
    bool submit_advanced(std::wstring_view endpoint,unsigned hz,unsigned count,const AdvancedProfile& profile){
        if(!observe(endpoint,hz,count))return false;
        return control.submit_advanced(rate,channels,profile);
    }
    ApoControlWorker::Snapshot snapshot()const{return control.snapshot();}
    void stop(){authorized=false;control.request_stop();}
    // Call on lifecycle thread, not the GUI thread. Stopping cannot cancel
    // a COM write already in progress. A fresh authorization is required
    // after the worker ends; this object remains bound to its original mix.
    void join(){control.join();}
};
}
