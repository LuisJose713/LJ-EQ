// Experimental diagnostic: enumerates endpoints only. Never initializes or starts a stream.
#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>
#include <mmdeviceapi.h>
#include <audioclient.h>
#include <functiondiscoverykeys_devpkey.h>
#include <propsys.h>
#include <wrl/client.h>
#include <ljeq/route_policy.hpp>
#include <iostream>
#include <memory>
#include <vector>
#include <utility>

using Microsoft::WRL::ComPtr;
namespace {
struct ComApartment {
    HRESULT result=CoInitializeEx(nullptr,COINIT_MULTITHREADED);
    ~ComApartment(){if(SUCCEEDED(result))CoUninitialize();}
};
struct TaskFree { void operator()(void* p) const noexcept {CoTaskMemFree(p);} };
struct Property {
    PROPVARIANT value;
    Property(){PropVariantInit(&value);}
    ~Property(){PropVariantClear(&value);}
};
bool describe(IMMDevice* device,ljeq::Flow flow,ljeq::Endpoint& out){
    LPWSTR raw_id=nullptr;
    if(FAILED(device->GetId(&raw_id))||!raw_id)return false;
    std::unique_ptr<wchar_t,TaskFree> id(raw_id);
    DWORD state=0;if(FAILED(device->GetState(&state)))return false;
    ljeq::Endpoint e{id.get(),L"(name unavailable)",flow,std::nullopt,state==DEVICE_STATE_ACTIVE};
    ComPtr<IPropertyStore> store;
    if(SUCCEEDED(device->OpenPropertyStore(STGM_READ,store.GetAddressOf()))){
        Property p;
        if(SUCCEEDED(store->GetValue(PKEY_Device_FriendlyName,&p.value))&&p.value.vt==VT_LPWSTR&&p.value.pwszVal)e.name=p.value.pwszVal;
    }
    ComPtr<IAudioClient> client;
    if(SUCCEEDED(device->Activate(__uuidof(IAudioClient),CLSCTX_ALL,nullptr,reinterpret_cast<void**>(client.GetAddressOf())))){
        WAVEFORMATEX* raw=nullptr;
        if(SUCCEEDED(client->GetMixFormat(&raw))&&raw){
            std::unique_ptr<WAVEFORMATEX,TaskFree> fmt(raw);
            ljeq::WaveFormat parsed{};
            // The COM API owns allocation size according to cbSize.
            if(fmt->cbSize<=4096&&ljeq::parse_wave_format(std::span<const std::uint8_t>(reinterpret_cast<const std::uint8_t*>(fmt.get()),18u+fmt->cbSize),parsed))e.mix=parsed;
        }
    }
    out=std::move(e);return true;
}
HRESULT enumerate(IMMDeviceEnumerator* enumerator,EDataFlow flow,std::vector<ljeq::Endpoint>& out){
    ComPtr<IMMDeviceCollection> devices;
    HRESULT hr=enumerator->EnumAudioEndpoints(flow,DEVICE_STATE_ACTIVE,devices.GetAddressOf());
    if(FAILED(hr))return hr;
    UINT count=0;hr=devices->GetCount(&count);if(FAILED(hr))return hr;
    for(UINT i=0;i<count;++i){
        ComPtr<IMMDevice> device;
        hr=devices->Item(i,device.GetAddressOf());if(FAILED(hr))return hr;
        ljeq::Endpoint e{};
        if(describe(device.Get(),flow==eCapture?ljeq::Flow::capture:ljeq::Flow::render,e))out.push_back(std::move(e));
        else std::wcerr<<L"Endpoint "<<i<<L" disappeared or could not be inspected.\n";
    }
    return S_OK;
}
void print(const std::vector<ljeq::Endpoint>& devices){
    for(const auto& d:devices){
        std::wcout<<(d.flow==ljeq::Flow::capture?L"CAPTURE ":L"RENDER ")<<d.name<<L"\n  ID: "<<d.id<<L"\n";
        if(d.mix){const auto& f=*d.mix;std::wcout<<L"  Mix: "<<f.rate<<L" Hz, "<<f.channels<<L" ch, "<<f.valid_bits<<L" valid bits / "<<f.container_bits<<L" container, "<<(f.type==ljeq::SampleType::ieee_float?L"float":L"integer")<<L"\n";}
        else std::wcout<<L"  Mix format unsupported or unavailable\n";
    }
}
}
int main(){
    ComApartment apartment;
    if(FAILED(apartment.result)){std::wcerr<<L"COM initialization failed: 0x"<<std::hex<<apartment.result<<L"\n";return 1;}
    ComPtr<IMMDeviceEnumerator> enumerator;
    HRESULT hr=CoCreateInstance(__uuidof(MMDeviceEnumerator),nullptr,CLSCTX_ALL,IID_PPV_ARGS(enumerator.GetAddressOf()));
    if(FAILED(hr)){std::wcerr<<L"MMDevice enumeration unavailable: 0x"<<std::hex<<hr<<L"\n";return 1;}
    std::vector<ljeq::Endpoint> devices;
    hr=enumerate(enumerator.Get(),eRender,devices);if(SUCCEEDED(hr))hr=enumerate(enumerator.Get(),eCapture,devices);
    if(FAILED(hr)){std::wcerr<<L"Endpoint query failed: 0x"<<std::hex<<hr<<L"\n";return 1;}
    print(devices);
    std::wcout<<L"Active endpoints inspected: "<<devices.size()<<L". No audio stream opened.\n";return 0;
}
