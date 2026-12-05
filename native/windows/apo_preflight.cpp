// Read-only compatibility diagnostic. No registration, registry writes,
// elevation, playback, property changes or service restarts.
#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include "apo_property_store.hpp"
#include <iostream>
#include <iomanip>
#include <mmdeviceapi.h>
#include <functiondiscoverykeys_devpkey.h>
using Microsoft::WRL::ComPtr;
namespace {
void report(const wchar_t* label,HRESULT hr){std::wcout<<label<<L": 0x"<<std::hex<<std::uppercase<<std::setw(8)<<std::setfill(L'0')<<static_cast<unsigned long>(hr)<<std::dec<<L"\n";}
int inspect(){
    auto hr=CoInitializeEx(nullptr,COINIT_MULTITHREADED);if(FAILED(hr)){report(L"COM",hr);return 2;}
    struct Apartment{~Apartment(){CoUninitialize();}} apartment;
    ComPtr<IMMDeviceEnumerator> enumerator;ComPtr<IMMDevice> endpoint;
    hr=CoCreateInstance(__uuidof(MMDeviceEnumerator),nullptr,CLSCTX_INPROC_SERVER,IID_PPV_ARGS(enumerator.GetAddressOf()));
    if(FAILED(hr)){report(L"Enumerator",hr);return 2;}
    hr=enumerator->GetDefaultAudioEndpoint(eRender,eMultimedia,endpoint.GetAddressOf());
    if(FAILED(hr)){report(L"Default render endpoint",hr);return 2;}
    LPWSTR raw=nullptr;hr=endpoint->GetId(&raw);
    struct Free{LPWSTR p;~Free(){CoTaskMemFree(p);}} owner{raw};
    if(FAILED(hr)||!raw){report(L"Endpoint ID",hr);return 2;}
    std::wstring_view id(raw);
    std::wcout<<L"Endpoint: "<<id<<L"\n";
    ComPtr<IPropertyStore> properties;
    if(SUCCEEDED(endpoint->OpenPropertyStore(STGM_READ,properties.GetAddressOf()))){
        ljeq::windows::PropertyValue value;
        if(SUCCEEDED(properties->GetValue(PKEY_Device_FriendlyName,&value.value))&&value.value.vt==VT_LPWSTR&&value.value.pwszVal)std::wcout<<L"Name: "<<value.value.pwszVal<<L"\n";
    }
    ComPtr<IPropertyStore> store;
    hr=ljeq::windows::open_user_profile_store(endpoint.Get(),STGM_READ,store.GetAddressOf());report(L"LJ-EQ CAPX user store read",hr);
    if(FAILED(hr)||!store){std::wcout<<L"NOT READY: context unavailable or access denied. No changes made.\n";return 3;}
    if(id.empty()||id.size()>ljeq::wire::endpoint_limit)return 2;
    std::array<char16_t,ljeq::wire::endpoint_limit> key{};
    for(std::size_t i=0;i<id.size();++i)key[i]=static_cast<char16_t>(id[i]);
    ljeq::wire::StereoMessage profile{};
    hr=ljeq::windows::read_profile_property(store.Get(),{key.data(),id.size()},profile);
    report(L"Profile read",hr);
    if(hr==S_OK)std::wcout<<L"Profile revision: "<<profile.sequence<<L"\n";
    else if(hr==S_FALSE)std::wcout<<L"Profile not configured.\n";
    else{std::wcout<<L"Profile unreadable or invalid. No changes made.\n";return 4;}
    std::wcout<<L"Store readable only. This does not prove native APO registration, write access or audible processing.\n";return 0;
}
}
int main(){try{return inspect();}catch(...){std::wcerr<<L"Preflight aborted. No changes made.\n";return 2;}}
