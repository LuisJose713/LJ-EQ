#pragma once
#include "default_output.hpp"
#include <cfgmgr32.h>
#include <future>

namespace studio_ui::auto_output {
using namespace live_detail;
struct Route {
    std::wstring master;
    ljeq::Endpoint input{},output{};
    bool direct=false;
};
inline std::wstring parent_id(const std::wstring& id){
    auto path=L"SWD\\MMDEVAPI\\"+id;
    DEVINST node{},parent{};
    wchar_t name[MAX_DEVICE_ID_LEN]{};
    if(CM_Locate_DevNodeW(&node,path.data(),CM_LOCATE_DEVNODE_NORMAL)!=CR_SUCCESS||
       CM_Get_Parent(&parent,node,0)!=CR_SUCCESS||
       CM_Get_Device_IDW(parent,name,MAX_DEVICE_ID_LEN,0)!=CR_SUCCESS)return {};
    CharUpperBuffW(name,static_cast<DWORD>(std::wcslen(name)));
    return name;
}
inline std::wstring property(IPropertyStore* store,const PROPERTYKEY& key){
    PROPVARIANT value{};std::wstring result;
    if(SUCCEEDED(store->GetValue(key,&value))&&value.vt==VT_LPWSTR&&value.pwszVal)result=value.pwszVal;
    PropVariantClear(&value);
    CharLowerBuffW(result.data(),static_cast<DWORD>(result.size()));return result;
}
// Only pair a VB-CABLE render and capture from the very same audio adapter.
// Do not initialize capture clients on microphones or unrelated devices.
inline Route discover(const std::wstring& current,const std::wstring& cooling_down){
    Apartment apartment;
    ComPtr<IMMDeviceEnumerator> en;
    Route r;
    if(FAILED(apartment.hr)||FAILED(CoCreateInstance(__uuidof(MMDeviceEnumerator),nullptr,CLSCTX_ALL,
         IID_PPV_ARGS(en.GetAddressOf())))||default_render_id(en.Get(),r.master)!=S_OK)return {};
    ComPtr<IMMDevice> device;
    ComPtr<IPropertyStore> props;
    if(FAILED(en->GetDevice(r.master.c_str(),device.GetAddressOf()))||
       FAILED(device->OpenPropertyStore(STGM_READ,props.GetAddressOf())))return {};
    const auto name=property(props.Get(),PKEY_Device_FriendlyName);
    if(name.empty())return {};
    if(!known_virtual(name)){r.direct=true;return r;}
    const auto adapter=parent_id(r.master);
    const auto vendor=property(props.Get(),PKEY_DeviceInterface_FriendlyName)+L" "+name;
    if(adapter.empty()||name.find(L"cable input")==name.npos||
       (vendor.find(L"vb-audio")==vendor.npos&&vendor.find(L"vb audio")==vendor.npos))return {};
    struct Candidate{int rank;std::wstring id;};
    std::vector<Candidate> options;
    std::wstring capture;
    for(auto flow:{eCapture,eRender}){
        ComPtr<IMMDeviceCollection> list;UINT count=0;
        if(FAILED(en->EnumAudioEndpoints(flow,DEVICE_STATE_ACTIVE,list.GetAddressOf()))||
           FAILED(list->GetCount(&count)))return {};
        for(UINT i=0;i<count;++i){
            ComPtr<IMMDevice> item;LPWSTR raw=nullptr;
            if(FAILED(list->Item(i,item.GetAddressOf()))||FAILED(item->GetId(&raw))||!raw)continue;
            std::unique_ptr<wchar_t,TaskFree> owner(raw);
            if(raw==r.master||raw==cooling_down)continue;
            const auto bus=parent_id(raw);
            if(bus.empty()||(flow==eCapture)!=(bus==adapter))continue;
            ComPtr<IPropertyStore> info;
            if(FAILED(item->OpenPropertyStore(STGM_READ,info.GetAddressOf())))continue;
            auto label=property(info.Get(),PKEY_Device_FriendlyName);
            if(flow==eCapture){
                if(label.find(L"cable output")==label.npos)continue;
                if(!capture.empty())return {};
                capture=raw;continue;
            }
            if(label.empty()||known_virtual(label))continue;
            PROPVARIANT value{};ULONG form=UnknownFormFactor;
            if(SUCCEEDED(info->GetValue(PKEY_AudioEndpoint_FormFactor,&value))&&value.vt==VT_UI4)form=value.ulVal;
            PropVariantClear(&value);
            const auto rank=ljeq::playback_priority(bus,label,form==Headphones||form==Headset,form==Speakers);
            if(rank)options.push_back({rank,raw});
        }
    }
    if(capture.empty())return {};
    std::sort(options.begin(),options.end(),[&](const Candidate& a,const Candidate& b){
        if(a.rank!=b.rank)return a.rank>b.rank;
        if((a.id==current)!=(b.id==current))return a.id==current;
        return a.id<b.id;
    });
    if(!options.empty()&&options.front().id==current){
        r.output.id=current;r.input.id=capture;return r;
    }
    Stream input;
    if(FAILED(inspect(en.Get(),capture.c_str(),eCapture,input)))return {};
    for(const auto& option:options){
        Stream output;
        if(FAILED(inspect(en.Get(),option.id.c_str(),eRender,output))||
           !ljeq::cable_compatible(input.info,output.info))continue;
        std::wstring latest;
        if(default_render_id(en.Get(),latest)!=S_OK||latest!=r.master)return {};
        r.input=input.info;r.output=output.info;return r;
    }
    return {};
}
}
