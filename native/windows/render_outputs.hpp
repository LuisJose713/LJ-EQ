#pragma once
#include "live_route.hpp"
#include <ljeq/output_detection.hpp>
#include <cfgmgr32.h>
#include <endpointvolume.h>
#include <audiopolicy.h>

namespace studio_ui::render_outputs {
using live_detail::ComPtr;
using namespace ljeq::outputs;

inline std::wstring identity(IMMDevice* device){
    LPWSTR p=nullptr;
    const auto hr=device->GetId(&p);
    std::unique_ptr<wchar_t,live_detail::TaskFree> release(p);
    return hr==S_OK&&p?p:L"";
}
inline HRESULT default_id(IMMDeviceEnumerator* enumerator,std::wstring& id){
    id.clear();
    ComPtr<IMMDevice> device;
    auto hr=enumerator->GetDefaultAudioEndpoint(eRender,eMultimedia,device.GetAddressOf());
    if(hr!=S_OK||!device)hr=enumerator->GetDefaultAudioEndpoint(eRender,eConsole,device.ReleaseAndGetAddressOf());
    if(hr!=S_OK||!device)return FAILED(hr)?hr:E_UNEXPECTED;
    id=identity(device.Get());
    return id.empty()?E_UNEXPECTED:S_OK;
}
// Use only the ancestry of this endpoint. Stop at an audio controller so
// a USB Bluetooth adapter is not mistaken for a USB audio peripheral.
inline Connection connection(const std::wstring& id){
    std::wstring node_id=L"SWD\\MMDEVAPI\\"+id;
    DEVINST node=0;
    if(node_id.size()>=MAX_DEVICE_ID_LEN||
       CM_Locate_DevNodeW(&node,node_id.data(),CM_LOCATE_DEVNODE_NORMAL)!=CR_SUCCESS)return Connection::other;
    for(int i=0;i<8;++i){
        DEVINST parent=0;
        wchar_t name[MAX_DEVICE_ID_LEN]{};
        if(CM_Get_Parent(&parent,node,0)!=CR_SUCCESS||
           CM_Get_Device_IDW(parent,name,MAX_DEVICE_ID_LEN,0)!=CR_SUCCESS)break;
        if(!_wcsnicmp(name,L"BTH",3)||!_wcsnicmp(name,L"BLUETOOTH",9))return Connection::bluetooth;
        if(!_wcsnicmp(name,L"USB\\",4))return Connection::usb;
        if(!_wcsnicmp(name,L"HDAUDIO\\",8)||!_wcsnicmp(name,L"INTELAUDIO\\",11))break;
        node=parent;
    }
    return Connection::other;
}
inline Kind form_factor(ULONG value){
    switch(value){
    case Speakers:return Kind::speakers;
    case Headphones:return Kind::phones;
    case Headset:return Kind::headset;
    case DigitalAudioDisplayDevice:return Kind::display;
    case LineLevel:return Kind::line;
    case SPDIF:case UnknownDigitalPassthrough:return Kind::digital;
    case RemoteNetworkDevice:return Kind::remote;
    default:return Kind::unknown;
    }
}
inline void describe(IMMDevice* device,Device& data){
    data.connection=connection(data.id);
    ComPtr<IPropertyStore> props;
    if(device->OpenPropertyStore(STGM_READ,props.GetAddressOf())==S_OK&&props){
        PROPVARIANT v{};
        if(props->GetValue(PKEY_Device_FriendlyName,&v)==S_OK&&v.vt==VT_LPWSTR&&v.pwszVal)
            data.name=v.pwszVal;
        PropVariantClear(&v);
        if(props->GetValue(PKEY_AudioEndpoint_FormFactor,&v)==S_OK&&v.vt==VT_UI4)
            data.kind=form_factor(v.ulVal);
        PropVariantClear(&v);
    }
    if(data.name.empty())data.name=L"Salida de Windows";
    for(auto& c:data.name)if(c<32)c=L' ';
    auto label=data.name;
    CharLowerBuffW(label.data(),static_cast<DWORD>(label.size()));
    if(live_detail::known_virtual(label)||label.find(L"voicemeeter")!=label.npos||label.find(L"virtual audio")!=label.npos)
        data.kind=Kind::virtual_device;
    else data.kind=describe_kind(data.kind,label,data.connection);
}

// Only schedule a refresh here. All Core Audio work stays on the owner MTA.
class Changes final:public IMMNotificationClient {
    std::atomic<ULONG> references{1};
    HRESULT changed() noexcept {dirty.store(true,std::memory_order_release);return S_OK;}
public:
    std::atomic<bool> dirty{true};
    HRESULT STDMETHODCALLTYPE QueryInterface(REFIID iid,void** out) override {
        if(!out)return E_POINTER;
        *out=nullptr;
        if(iid!=__uuidof(IUnknown)&&iid!=__uuidof(IMMNotificationClient))return E_NOINTERFACE;
        *out=static_cast<IMMNotificationClient*>(this);AddRef();return S_OK;
    }
    ULONG STDMETHODCALLTYPE AddRef() override {return ++references;}
    ULONG STDMETHODCALLTYPE Release() override {const auto n=--references;if(!n)delete this;return n;}
    HRESULT STDMETHODCALLTYPE OnDeviceAdded(LPCWSTR) override {return changed();}
    HRESULT STDMETHODCALLTYPE OnDeviceRemoved(LPCWSTR) override {return changed();}
    HRESULT STDMETHODCALLTYPE OnDeviceStateChanged(LPCWSTR,DWORD) override {return changed();}
    HRESULT STDMETHODCALLTYPE OnDefaultDeviceChanged(EDataFlow flow,ERole,LPCWSTR) override {
        return flow==eCapture?S_OK:changed();
    }
    HRESULT STDMETHODCALLTYPE OnPropertyValueChanged(LPCWSTR,const PROPERTYKEY key) override {
        if(IsEqualPropertyKey(key,PKEY_Device_FriendlyName)||IsEqualPropertyKey(key,PKEY_AudioEndpoint_FormFactor)||
           IsEqualPropertyKey(key,PKEY_AudioEngine_DeviceFormat))return changed();
        return S_OK;
    }
};
struct Probe {
    Device data;
    ComPtr<IMMDevice> device;
    ComPtr<IAudioEndpointVolume> volume;
    ComPtr<IAudioSessionManager2> sessions;
    bool tried_sessions=false;
#if defined(_MSC_VER) || defined(__IAudioMeterInformation_INTERFACE_DEFINED__)
    ComPtr<IAudioMeterInformation> meter;
#endif
    template<class T> static void open(IMMDevice* d,ComPtr<T>& p){
        if(d->Activate(__uuidof(T),CLSCTX_ALL,nullptr,reinterpret_cast<void**>(p.GetAddressOf()))!=S_OK)p.Reset();
    }
    Probe(IMMDevice* d,std::wstring id):device(d){
        data.id=std::move(id);
        describe(d,data);
        open(d,volume);
#if defined(_MSC_VER) || defined(__IAudioMeterInformation_INTERFACE_DEFINED__)
        open(d,meter);
#endif
    }
    Activity sample(){
        data.muted_idle=false;
        BOOL silent=FALSE;float level=0;
        if(volume&&((volume->GetMute(&silent)==S_OK&&silent)||
           (volume->GetMasterVolumeLevelScalar(&level)==S_OK&&level==0))){
            // Endpoint mute alone does not rule out pre-volume audio.
            data.muted_idle=session_activity(true)==Activity::idle;
            return Activity::muted;
        }
#if defined(_MSC_VER) || defined(__IAudioMeterInformation_INTERFACE_DEFINED__)
        if(meter){
            float peak=0;
            if(meter->GetPeakValue(&peak)==S_OK&&peak>=0&&peak<=1)
                return peak>0.00001f?Activity::signal:Activity::idle;
        }
#endif
        return session_activity(false);
    }
    Activity session_activity(bool include_muted){
        // Fallback for devices/SDKs without a peak meter. An open session
        // is not proof of a signal. Ignore Studio's own loopback client.
        BOOL silent=FALSE;float level=0;
        if(!tried_sessions){open(device.Get(),sessions);tried_sessions=true;}
        ComPtr<IAudioSessionEnumerator> list;
        int n=0;
        if(!sessions||sessions->GetSessionEnumerator(list.GetAddressOf())!=S_OK||!list||
           list->GetCount(&n)!=S_OK||n<0||n>1024)return Activity::unavailable;
        for(int i=0;i<n;++i){
            ComPtr<IAudioSessionControl> base;
            ComPtr<IAudioSessionControl2> control;
            ComPtr<ISimpleAudioVolume> session_volume;
            AudioSessionState state{};DWORD pid=0;
            if(list->GetSession(i,base.GetAddressOf())!=S_OK||!base||base->GetState(&state)!=S_OK)
                return Activity::unavailable;
            if(state!=AudioSessionStateActive)continue;
            if(FAILED(base.As(&control))||FAILED(control->GetProcessId(&pid)))return Activity::unavailable;
            if(pid==GetCurrentProcessId())continue;
            if(include_muted)return Activity::session;
            if(control->IsSystemSoundsSession()==S_OK)continue;
            if(SUCCEEDED(base.As(&session_volume))&&
               ((session_volume->GetMute(&silent)==S_OK&&silent)||
                (session_volume->GetMasterVolume(&level)==S_OK&&level==0)))continue;
            return Activity::session;
        }
        return Activity::idle;
    }
};

class Scanner {
    ComPtr<IMMDeviceEnumerator> enumerator;
    ComPtr<Changes> events;
    std::vector<Probe> probes;
    bool subscribed=false,partial=false;
    std::wstring primary;
    ULONGLONG next=0;
    void refresh(){
        probes.clear();primary.clear();partial=false;
        if(!enumerator){
            if(CoCreateInstance(__uuidof(MMDeviceEnumerator),nullptr,CLSCTX_INPROC_SERVER,
                                IID_PPV_ARGS(enumerator.GetAddressOf()))!=S_OK||!enumerator){
                partial=true;return;
            }
            if(events)subscribed=enumerator->RegisterEndpointNotificationCallback(events.Get())==S_OK;
        }
        default_id(enumerator.Get(),primary);
        ComPtr<IMMDeviceCollection> devices;
        UINT count=0;
        if(enumerator->EnumAudioEndpoints(eRender,DEVICE_STATE_ACTIVE,devices.GetAddressOf())!=S_OK||
           !devices||devices->GetCount(&count)!=S_OK||count>256){partial=true;return;}
        for(UINT i=0;i<count;++i){
            ComPtr<IMMDevice> d;
            DWORD state=0;
            if(devices->Item(i,d.GetAddressOf())!=S_OK||!d||d->GetState(&state)!=S_OK||state!=DEVICE_STATE_ACTIVE){
                partial=true;continue;
            }
            auto id=identity(d.Get());
            if(id.empty()||std::any_of(probes.begin(),probes.end(),[&](const auto& p){return p.data.id==id;})){
                partial=true;continue;
            }
            probes.emplace_back(d.Get(),std::move(id));
        }
    }
public:
    explicit Scanner(bool listen){if(listen)events.Attach(new Changes);}
    Scanner(const Scanner&)=delete;
    Scanner& operator=(const Scanner&)=delete;
    ~Scanner(){if(subscribed)enumerator->UnregisterEndpointNotificationCallback(events.Get());}
    Inventory read(ULONGLONG now){
        const bool changed=events&&events->dirty.exchange(false,std::memory_order_acq_rel);
        if(changed||now>=next){
            refresh();
            next=now+(partial||!subscribed?1500:8000);
        }
        Inventory result;
        result.primary=primary;result.partial=partial;
        result.devices.reserve(probes.size());
        for(auto& p:probes){
            p.data.activity=p.sample();
            result.devices.push_back(p.data);
        }
        if(!primary.empty()&&!result.find(primary))result.partial=true;
        return result;
    }
};
}
