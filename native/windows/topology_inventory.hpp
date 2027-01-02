#pragma once
// CLI-only, read-only inventory. No driver handles, streams or writes.
#include <windows.h>
#include <mmdeviceapi.h>
#include <devicetopology.h>
#include <functiondiscoverykeys_devpkey.h>
#include <cfgmgr32.h>
#include <wrl/client.h>
#include <array>
#include <algorithm>
#include <vector>
#include <string>
#include <ostream>
namespace ljeq::windows {
namespace topology_review {
using Microsoft::WRL::ComPtr;
struct TaskString {
    LPWSTR p=nullptr;
    ~TaskString(){CoTaskMemFree(p);}
};
struct Property {
    PROPVARIANT v;
    Property(){PropVariantInit(&v);}
    ~Property(){PropVariantClear(&v);}
};
inline void parent(std::wostream& out,const std::wstring& id){
    std::wstring swd=L"SWD\\MMDEVAPI\\"+id;
    DEVINST node=0,parent_node=0;
    std::array<wchar_t,MAX_DEVICE_ID_LEN> actual{},parent_id{};
    if(swd.size()<MAX_DEVICE_ID_LEN&&
       CM_Locate_DevNodeW(&node,swd.data(),CM_LOCATE_DEVNODE_PHANTOM)==CR_SUCCESS&&
       CM_Get_Device_IDW(node,actual.data(),static_cast<ULONG>(actual.size()),0)==CR_SUCCESS&&
       CompareStringOrdinal(swd.c_str(),-1,actual.data(),-1,TRUE)==CSTR_EQUAL&&
       CM_Get_Parent(&parent_node,node,0)==CR_SUCCESS&&
       CM_Get_Device_IDW(parent_node,parent_id.data(),static_cast<ULONG>(parent_id.size()),0)==CR_SUCCESS&&parent_id[0])
        out<<L"PnP immediate parent (review only): "<<parent_id.data()<<L"\n";
    else out<<L"PnP immediate parent unavailable.\n";
}
inline void connector(std::wostream& out,IMMDevice* device){
    ComPtr<IDeviceTopology> topo;
    ComPtr<IConnector> source,connected;
    ComPtr<IPart> part;
    UINT count=0,local=0;
    GUID subtype{};
    if(device->Activate(__uuidof(IDeviceTopology),CLSCTX_ALL,nullptr,
       reinterpret_cast<void**>(topo.GetAddressOf()))==S_OK&&topo&&
       topo->GetConnectorCount(&count)==S_OK&&count==1&&
       topo->GetConnector(0,source.GetAddressOf())==S_OK&&source&&
       source->GetConnectedTo(connected.GetAddressOf())==S_OK&&connected&&
       connected.As(&part)==S_OK&&part&&part->GetLocalId(&local)==S_OK&&part->GetSubType(&subtype)==S_OK){
        TaskString adapter;
        if(source->GetDeviceIdConnectedTo(&adapter.p)==S_OK&&adapter.p)
            out<<L"Connected adapter opaque ID: "<<adapter.p<<L"\n";
        std::array<wchar_t,40> guid{};
        if(StringFromGUID2(subtype,guid.data(),static_cast<int>(guid.size())))
            out<<L"Connected adapter part local ID (not a pin factory index): "<<local<<L"\n"
               <<L"Connected adapter part subtype (advisory): "<<guid.data()<<L"\n";
        else out<<L"Adapter subtype conversion unavailable.\n";
    }else out<<L"Connected adapter part unavailable.\n";
}
}
inline int inspect_topology_inventory(std::wostream& out){
    using namespace topology_review;
    const auto initialized=CoInitializeEx(nullptr,COINIT_MULTITHREADED);
    if(FAILED(initialized))return 2;
    struct Apartment{~Apartment(){CoUninitialize();}} apartment;
    ComPtr<IMMDeviceEnumerator> enumerator;
    if(CoCreateInstance(__uuidof(MMDeviceEnumerator),nullptr,CLSCTX_INPROC_SERVER,IID_PPV_ARGS(enumerator.GetAddressOf()))!=S_OK||!enumerator)return 2;
    ComPtr<IMMDeviceCollection> devices;
    if(enumerator->EnumAudioEndpoints(eAll,DEVICE_STATEMASK_ALL,devices.GetAddressOf())!=S_OK||!devices)return 2;
    UINT count=0;
    if(devices->GetCount(&count)!=S_OK||count>256)return 2;
    out<<L"READ-ONLY TOPOLOGY REVIEW - NOT DEPLOYMENT APPROVAL\n";
    constexpr PROPERTYKEY association={{0x1da5d803,0xd492,0x4edd,{0x8c,0x23,0xe0,0xc0,0xff,0xee,0x7f,0x0e}},2};
    unsigned inspected=0;
    std::vector<std::wstring> seen;
    for(UINT i=0;i<count;++i){
        ComPtr<IMMDevice> device;
        if(devices->Item(i,device.GetAddressOf())!=S_OK||!device)continue;
        TaskString id;
        if(device->GetId(&id.p)!=S_OK||!id.p||!*id.p)continue;
        const std::wstring identity(id.p);
        if(identity.size()>4096||std::find(seen.begin(),seen.end(),identity)!=seen.end())continue;
        seen.push_back(identity);
        DWORD state=0;
        ComPtr<IMMEndpoint> ep;
        EDataFlow flow=eAll;
        if(device->GetState(&state)!=S_OK||device.As(&ep)!=S_OK||!ep||
           ep->GetDataFlow(&flow)!=S_OK||(flow!=eRender&&flow!=eCapture))continue;
        out<<L"Endpoint: "<<identity<<L"\nFlow: "<<(flow==eRender?L"render":L"capture")<<L"\nState: "<<state<<L"\n";
        ComPtr<IPropertyStore> props;
        if(device->OpenPropertyStore(STGM_READ,props.GetAddressOf())==S_OK&&props){
            Property name,value;
            if(props->GetValue(PKEY_Device_FriendlyName,&name.v)==S_OK&&name.v.vt==VT_LPWSTR&&name.v.pwszVal)
                out<<L"Name: "<<name.v.pwszVal<<L"\n";
            if(props->GetValue(association,&value.v)==S_OK&&value.v.vt==VT_LPWSTR&&value.v.pwszVal)
                out<<L"Endpoint association property (advisory): "<<value.v.pwszVal<<L"\n";
            else out<<L"Endpoint association property unavailable or not a string.\n";
        }else out<<L"Endpoint properties unavailable.\n";
        parent(out,identity);
        connector(out,device.Get());
        TaskString final_id;DWORD final_state=0;
        if(device->GetId(&final_id.p)!=S_OK||!final_id.p||identity!=final_id.p||
           device->GetState(&final_state)!=S_OK||final_state!=state)
            out<<L"Endpoint row invalidated by state or identity change.\n";
        else ++inspected;
        out<<L"\n";
    }
    out<<L"Inspected "<<inspected<<L" of "<<count<<L" endpoint rows (all states). Missing properties or topology remain unresolved.\n"
       <<L"No direct KS pin factory category verification, stream initialization, registration or settings changes performed.\n";
    return inspected==count?0:5;
}
}
