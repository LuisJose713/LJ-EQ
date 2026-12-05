#pragma once
#include <windows.h>
#include <audioenginebaseapo.h>
#include <audioengineextensionapo.h>
#include <mmdeviceapi.h>
#include <wrl/client.h>
#include <string>
#include <cstring>
#include "apo_trial_id.hpp"
namespace ljeq::windows {
struct SystemContext {
    std::wstring endpoint_id;
    Microsoft::WRL::ComPtr<IMMDevice> endpoint;
    bool capx=false;
    GUID mode{};
    bool discovery_only=false;
};
// Called only during non-RT initialization. Validate the entire header before
// touching any COM pointer. SDK owns the lifetime of the supplied structures.
inline HRESULT system_context(UINT32 size,const BYTE* bytes,SystemContext& out){
    if(!bytes)return E_POINTER;
    if(size!=sizeof(APOInitSystemEffects)&&size!=sizeof(APOInitSystemEffects2)&&size!=sizeof(APOInitSystemEffects3))return E_INVALIDARG;
    APOInitBaseStruct header{};std::memcpy(&header,bytes,sizeof(header));
    if(header.cbSize!=size||header.clsid!=CLSID_LJEQ_System)return E_INVALIDARG;
    IMMDeviceCollection* collection=nullptr;SystemContext next{};
    if(size==sizeof(APOInitSystemEffects3)){
        APOInitSystemEffects3 data{};std::memcpy(&data,bytes,sizeof(data));
        collection=data.pDeviceCollection;next.mode=data.AudioProcessingMode;
        next.discovery_only=data.InitializeForDiscoveryOnly!=FALSE;next.capx=true;
    }else if(size==sizeof(APOInitSystemEffects2)){
        APOInitSystemEffects2 data{};std::memcpy(&data,bytes,sizeof(data));
        collection=data.pDeviceCollection;next.mode=data.AudioProcessingMode;
        next.discovery_only=data.InitializeForDiscoveryOnly!=FALSE;
    }else{
        APOInitSystemEffects data{};std::memcpy(&data,bytes,sizeof(data));
        collection=data.pDeviceCollection;
    }
    if(!collection)return E_INVALIDARG;
    UINT count=0;auto hr=collection->GetCount(&count);
    if(FAILED(hr)||!count)return FAILED(hr)?hr:E_INVALIDARG;
    Microsoft::WRL::ComPtr<IMMDevice> endpoint;
    hr=collection->Item(count-1,endpoint.GetAddressOf());
    if(FAILED(hr)||!endpoint)return FAILED(hr)?hr:E_INVALIDARG;
    Microsoft::WRL::ComPtr<IMMEndpoint> direction;
    hr=endpoint.As(&direction);if(FAILED(hr))return hr;
    EDataFlow flow=eAll;hr=direction->GetDataFlow(&flow);
    if(FAILED(hr)||flow!=eRender)return FAILED(hr)?hr:E_INVALIDARG;
    LPWSTR raw=nullptr;hr=endpoint->GetId(&raw);
    struct Free {LPWSTR value;~Free(){CoTaskMemFree(value);}} owner{raw};
    if(FAILED(hr)||!raw||!*raw)return FAILED(hr)?hr:E_INVALIDARG;
    try{next.endpoint_id=raw;next.endpoint=std::move(endpoint);out=std::move(next);}
    catch(...){return E_OUTOFMEMORY;}
    return S_OK;
}
}
