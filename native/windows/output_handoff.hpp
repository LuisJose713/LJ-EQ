#pragma once
#include "auto_output.hpp"
#include "profile_dialog.hpp"

namespace studio_ui::handoff {
using namespace live_detail;
// Windows exposes no public setter for the user's default render device.
// Isolate the optional PolicyConfig ABI. Only SetDefaultEndpoint is used.
struct Policy: IUnknown {
    virtual HRESULT STDMETHODCALLTYPE slot0()=0;
    virtual HRESULT STDMETHODCALLTYPE slot1()=0;
    virtual HRESULT STDMETHODCALLTYPE slot2()=0;
    virtual HRESULT STDMETHODCALLTYPE slot3()=0;
    virtual HRESULT STDMETHODCALLTYPE slot4()=0;
    virtual HRESULT STDMETHODCALLTYPE slot5()=0;
    virtual HRESULT STDMETHODCALLTYPE slot6()=0;
    virtual HRESULT STDMETHODCALLTYPE slot7()=0;
    virtual HRESULT STDMETHODCALLTYPE slot8()=0;
    virtual HRESULT STDMETHODCALLTYPE slot9()=0;
    virtual HRESULT STDMETHODCALLTYPE SetDefaultEndpoint(PCWSTR,ERole)=0;
};
struct Defaults {
    Apartment apartment{COINIT_APARTMENTTHREADED};
    ComPtr<IMMDeviceEnumerator> devices;
    ComPtr<Policy> policy;
    Defaults(){
        if(FAILED(apartment.hr)&&apartment.hr!=RPC_E_CHANGED_MODE)return;
        CoCreateInstance(__uuidof(MMDeviceEnumerator),nullptr,CLSCTX_ALL,IID_PPV_ARGS(devices.GetAddressOf()));
    }
    std::wstring read(ERole role){
        ComPtr<IMMDevice> endpoint;
        LPWSTR raw=nullptr;
        if(!devices||FAILED(devices->GetDefaultAudioEndpoint(eRender,role,endpoint.GetAddressOf()))||
           !endpoint||FAILED(endpoint->GetId(&raw))||!raw)return {};
        std::unique_ptr<wchar_t,TaskFree> id(raw);
        return id.get();
    }
    bool connect(){
        constexpr GUID clsid={0x870af99c,0x171d,0x4f9e,{0xaf,0x0d,0xe6,0x3d,0xf4,0x0c,0x2b,0xc9}};
        constexpr GUID iid={0xf8679f50,0x850a,0x41cf,{0x9c,0x72,0x43,0x0f,0x29,0x02,0x90,0xc8}};
        return SUCCEEDED(CoCreateInstance(clsid,nullptr,CLSCTX_INPROC_SERVER,iid,
            reinterpret_cast<void**>(policy.GetAddressOf())))&&policy;
    }
    bool move(const std::wstring& from,const std::wstring& to,bool console,bool resuming=false){
        return policy&&ljeq::move_playback(from,to,console,resuming,
            [&](bool secondary){return read(secondary?eConsole:eMultimedia);},
            [&](bool secondary){return SUCCEEDED(policy->SetDefaultEndpoint(to.c_str(),secondary?eConsole:eMultimedia));});
    }
    bool volume(const std::wstring& id,ComPtr<IAudioEndpointVolume>& level){
        ComPtr<IMMDevice> device;DWORD state=0;
        return SUCCEEDED(devices->GetDevice(id.c_str(),device.GetAddressOf()))&&device&&
            SUCCEEDED(device->GetState(&state))&&state==DEVICE_STATE_ACTIVE&&
            SUCCEEDED(device->Activate(__uuidof(IAudioEndpointVolume),CLSCTX_ALL,nullptr,
                reinterpret_cast<void**>(level.GetAddressOf())))&&level;
    }
    bool limit(const std::wstring& from,const std::wstring& to){
        ComPtr<IAudioEndpointVolume> source,target;
        BOOL muted=FALSE;float cable=0,physical=0;
        if(!volume(from,source)||!volume(to,target)||FAILED(source->GetMute(&muted))||
           FAILED(source->GetMasterVolumeLevelScalar(&cable))||
           FAILED(target->GetMasterVolumeLevelScalar(&physical)))return false;
        const auto ceiling=ljeq::handoff_level(muted!=FALSE,cable,physical);
        if(!ceiling)return false;
        if(muted)return SUCCEEDED(target->SetMute(TRUE,nullptr));
        return *ceiling>=physical||SUCCEEDED(target->SetMasterVolumeLevelScalar(*ceiling,nullptr));
    }
};
struct ReturnPath {
    std::wstring cable,physical;
    bool console=false;
};
inline std::filesystem::path marker(std::filesystem::path session){return session+=L".audio-return";}
inline void remember(const std::filesystem::path& session,const ReturnPath& route){
    if(session.empty())return;
    const std::wstring record=(route.console?L"1\n":L"0\n")+route.cable+L"\n"+route.physical;
    save_profile(marker(session),std::string(record.begin(),record.end()));
}
inline ReturnPath previous(const std::filesystem::path& session){
    std::string raw;
    if(session.empty()||!read_profile_bytes(marker(session),raw)||raw.size()>512||raw.size()<5||
       (raw[0]!='0'&&raw[0]!='1')||raw[1]!='\n')return {};
    const auto pos=raw.find('\n',2);
    if(pos==raw.npos||pos==2||pos+1==raw.size()||raw.find('\0')!=raw.npos)return {};
    return {std::wstring(raw.begin()+2,raw.begin()+pos),std::wstring(raw.begin()+pos+1,raw.end()),raw[0]=='1'};
}
inline void forget(const std::filesystem::path& session){
    if(session.empty())return;
    std::error_code error;
    std::filesystem::remove(marker(session),error);
}
inline bool leave(const std::filesystem::path& session,const std::wstring& current,bool bridge){
    Defaults system;
    const auto id=system.read(eMultimedia);
    if(id.empty())return !bridge;
    const auto route=auto_output::discover(current,{},{},{},{},{},true);
    if(route.direct)return true;
    if(route.master!=id||route.output.id.empty())return !bridge;
    const bool console=system.read(eConsole)==id;
    if(!system.connect()||system.read(eMultimedia)!=id||!system.limit(id,route.output.id)||
       !system.move(id,route.output.id,console))return false;
    remember(session,{id,route.output.id,console});
    return true;
}
}
