#pragma once
#include <windows.h>
#include <mmdeviceapi.h>
#include <audioclient.h>
#include <functiondiscoverykeys_devpkey.h>
#include <propsys.h>
#include <wrl/client.h>
#include <cwctype>
#include <memory>
#include <string>
#include <vector>
#include <atomic>
#include <mutex>
#include <thread>
#include <stop_token>
#include <chrono>
#include <utility>
#include <ljeq/route_policy.hpp>
#include <ljeq/studio_session.hpp>
namespace studio_ui::live_detail {
using Microsoft::WRL::ComPtr;
struct Apartment {
    HRESULT hr;
    explicit Apartment(DWORD model=COINIT_MULTITHREADED):hr(CoInitializeEx(nullptr,model)){}
    ~Apartment(){if(SUCCEEDED(hr))CoUninitialize();}
};
struct TaskFree {void operator()(void* p)const noexcept{CoTaskMemFree(p);}};
struct Event {
    HANDLE value;
    explicit Event(bool manual_reset=false):value(CreateEventW(nullptr,manual_reset?TRUE:FALSE,FALSE,nullptr)){}
    Event(const Event&)=delete;Event& operator=(const Event&)=delete;
    ~Event(){if(value)CloseHandle(value);}
};
// Callback destruction synchronizes with any concurrent stop request before
// closing the event. The callback never accesses a stream or UI object.
class StopSignal {
    struct Notify {HANDLE handle;void operator()()const noexcept{if(handle)SetEvent(handle);}};
    Event event{true};
    std::stop_callback<Notify> callback;
public:
    explicit StopSignal(std::stop_token token):callback(token,Notify{event.value}){}
    HANDLE get()const noexcept{return event.value;}
};
struct Stream {
    Event ready;
    ComPtr<IMMDevice> device;
    ComPtr<IAudioClient> client;
    std::unique_ptr<WAVEFORMATEX,TaskFree> format;
    ljeq::Endpoint info{};
    UINT32 capacity=0;
    bool started=false;
    ~Stream(){stop();}
    HRESULT stop(){if(!started)return S_OK;const auto hr=client->Stop();if(SUCCEEDED(hr))started=false;return hr;}
    HRESULT start(){HRESULT hr=client->Start();started=SUCCEEDED(hr);return hr;}
};
inline bool known_virtual(std::wstring name){
    for(auto& c:name)c=static_cast<wchar_t>(std::towlower(c));
    return name.find(L"vb-audio")!=std::wstring::npos||name.find(L"vb audio")!=std::wstring::npos||name.find(L"cable output")!=std::wstring::npos||name.find(L"cable input")!=std::wstring::npos;
}
inline HRESULT inspect(IMMDeviceEnumerator* en,const wchar_t* id,EDataFlow requested,Stream& s){
    HRESULT hr=en->GetDevice(id,s.device.GetAddressOf());if(FAILED(hr))return hr;
    ComPtr<IMMEndpoint> endpoint;hr=s.device.As(&endpoint);if(FAILED(hr))return hr;
    EDataFlow flow=eAll;hr=endpoint->GetDataFlow(&flow);if(FAILED(hr))return hr;
    if(flow!=requested)return E_INVALIDARG;
    DWORD state=0;hr=s.device->GetState(&state);if(FAILED(hr))return hr;if(state!=DEVICE_STATE_ACTIVE)return E_FAIL;
    LPWSTR raw_id=nullptr;hr=s.device->GetId(&raw_id);if(FAILED(hr)||!raw_id)return E_FAIL;
    std::unique_ptr<wchar_t,TaskFree> actual_id(raw_id);
    s.info={actual_id.get(),L"",flow==eCapture?ljeq::Flow::capture:ljeq::Flow::render,std::nullopt,true};
    ComPtr<IPropertyStore> store;
    hr=s.device->OpenPropertyStore(STGM_READ,store.GetAddressOf());if(FAILED(hr))return hr;
    PROPVARIANT p;PropVariantInit(&p);hr=store->GetValue(PKEY_Device_FriendlyName,&p);
    if(SUCCEEDED(hr)&&p.vt==VT_LPWSTR&&p.pwszVal)s.info.name=p.pwszVal;
    PropVariantClear(&p);if(s.info.name.empty())return E_FAIL;
    hr=s.device->Activate(__uuidof(IAudioClient),CLSCTX_ALL,nullptr,reinterpret_cast<void**>(s.client.GetAddressOf()));if(FAILED(hr))return hr;
    WAVEFORMATEX* raw=nullptr;hr=s.client->GetMixFormat(&raw);if(FAILED(hr)||!raw)return E_FAIL;s.format.reset(raw);
    ljeq::WaveFormat f{};
    if(raw->cbSize>4096||!ljeq::parse_wave_format(std::span<const std::uint8_t>(reinterpret_cast<const std::uint8_t*>(raw),18u+raw->cbSize),f,flow==eCapture))return E_INVALIDARG;
    s.info.mix=f;return S_OK;
}
}
