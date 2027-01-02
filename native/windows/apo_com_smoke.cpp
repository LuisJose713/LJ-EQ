// SDK smoke test only. Load explicit local DLL; no registry or audio device access.
#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>
#include <audioenginebaseapo.h>
#include <wrl/client.h>
#include "apo_trial_id.hpp"
#include "apo_trial_control.hpp"
#include "apo_system_context.hpp"
#include <iostream>
#include <fstream>
#include <filesystem>
#include <string>
#include <algorithm>
#include <cstdio>
#include <cwctype>
#include <cwchar>
#include <iterator>
using Microsoft::WRL::ComPtr;
// Compare the actual COM registration properties with the INF shipped by
// this checkout. Test only; do not register or install a driver.
bool matches_inf(const APO_REG_PROPERTIES& p,const wchar_t* path){
    std::ifstream input{std::filesystem::path(path)};
    if(!input)return false;
    std::string content((std::istreambuf_iterator<char>(input)),{});
    content.erase(std::remove(content.begin(),content.end(),'\r'),content.end());
    const auto contains_line=[&](const std::string& line){return ("\n"+content+"\n").find("\n"+line+"\n")!=std::string::npos;};
    const std::string prefix="HKR,AudioEngine\\AudioProcessingObjects\\%SystemCLSID%,";
    const auto number=[&](const char* key,UINT32 value){
        return contains_line(prefix+key+",0x00010001,"+std::to_string(value));
    };
    char flags[16]{};std::snprintf(flags,sizeof(flags),"0x%08x",static_cast<unsigned>(p.Flags));
    if(p.u32NumAPOInterfaces!=1)return false;
    wchar_t guid[40]{},clsid[40]{};
    if(!StringFromGUID2(p.iidAPOInterfaceList[0],guid,40)||!StringFromGUID2(p.clsid,clsid,40))return false;
    // StringFromGUID2 produce solo dígitos hexadecimales, llaves y guiones ASCII.
    const auto ascii_guid=[](const wchar_t* text,bool upper){
        std::string result;
        for(;*text;++text){
            const auto c=upper?std::towupper(*text):std::towlower(*text);
            if(c>0x7f)return std::string{};
            result.push_back(static_cast<char>(c));
        }
        return result;
    };
    const auto interface_id=ascii_guid(guid,true),class_id=ascii_guid(clsid,false);
    if(interface_id.empty()||class_id.empty())return false;
    return p.u32NumAPOInterfaces==1&&contains_line(prefix+"Flags,0x00010001,"+flags)&&
        number("MajorVersion",p.u32MajorVersion)&&number("MinorVersion",p.u32MinorVersion)&&
        number("MinInputConnections",p.u32MinInputConnections)&&number("MaxInputConnections",p.u32MaxInputConnections)&&
        number("MinOutputConnections",p.u32MinOutputConnections)&&number("MaxOutputConnections",p.u32MaxOutputConnections)&&
        number("MaxInstances",p.u32MaxInstances)&&number("NumAPOInterfaces",p.u32NumAPOInterfaces)&&
        contains_line(prefix+"APOInterface0,,\""+interface_id+"\"")&&
        contains_line("SystemCLSID=\""+class_id+"\"")&&
        contains_line("%ComponentName%=LJEQ_Install,APO\\VEN_LJEQ&CID_LAB_APO");
}
// Inspect the PE resources without executing DllMain or loading dependencies.
// The protected audio host must not encounter an embedded manifest.
BOOL CALLBACK manifest_found(HMODULE,LPCWSTR,LPWSTR,LONG_PTR data){
    *reinterpret_cast<bool*>(data)=true;
    return TRUE;
}
bool no_embedded_manifest(const wchar_t* path){
    HMODULE image=LoadLibraryExW(path,nullptr,LOAD_LIBRARY_AS_IMAGE_RESOURCE|LOAD_LIBRARY_AS_DATAFILE_EXCLUSIVE);
    if(!image)return false;
    bool found=false;
    SetLastError(ERROR_SUCCESS);
    const auto ok=EnumResourceNamesW(image,MAKEINTRESOURCEW(24),manifest_found,reinterpret_cast<LONG_PTR>(&found));
    const auto error=GetLastError();
    FreeLibrary(image);
    return !found&&!ok&&(error==ERROR_RESOURCE_TYPE_NOT_FOUND||error==ERROR_RESOURCE_DATA_NOT_FOUND);
}
int wmain(int argc,wchar_t** argv){
    if(argc!=2&&argc!=3)return 2;
    if(!no_embedded_manifest(argv[1])){std::cerr<<"FAIL: embedded manifest or unreadable APO resource table\n";return 1;}
    std::cout<<"OK: no embedded APO manifest\n";
    if(GetModuleHandleW(L"ljeq_native.dll"))return 1;
    HMODULE dll=LoadLibraryExW(argv[1],nullptr,LOAD_LIBRARY_SEARCH_DLL_LOAD_DIR|LOAD_LIBRARY_SEARCH_SYSTEM32);
    if(!dll)return 1;
    if(GetModuleHandleW(L"ljeq_native.dll")){FreeLibrary(dll);std::cerr<<"FAIL: effect depends on sibling DSP DLL\n";return 1;}
    auto get=reinterpret_cast<HRESULT(WINAPI*)(REFCLSID,REFIID,void**)>(GetProcAddress(dll,"DllGetClassObject"));
    auto unload=reinterpret_cast<HRESULT(WINAPI*)()>(GetProcAddress(dll,"DllCanUnloadNow"));
    int code=1;
    if(get&&unload&&unload()==S_OK){
        ComPtr<IClassFactory> f;ComPtr<IAudioProcessingObject> apo;ComPtr<IAudioProcessingObjectRT> rt;
        ComPtr<IAudioProcessingObjectConfiguration> config;
        if(SUCCEEDED(get(CLSID_LJEQ_Trial,IID_PPV_ARGS(f.GetAddressOf())))&&unload()==S_FALSE&&
           SUCCEEDED(f->CreateInstance(nullptr,IID_PPV_ARGS(apo.GetAddressOf())))&&
           SUCCEEDED(apo.As(&rt))&&SUCCEEDED(apo.As(&config))&&
           SUCCEEDED(apo->Initialize(0,nullptr))&&apo->Initialize(0,nullptr)==APOERR_ALREADY_INITIALIZED&&
           SUCCEEDED(apo->Reset())&&rt->CalcInputFrames(480)==480&&rt->CalcOutputFrames(480)==480){
            APO_REG_PROPERTIES* props=nullptr;
            if(SUCCEEDED(apo->GetRegistrationProperties(&props))&&props&&props->clsid==CLSID_LJEQ_Trial&&props->u32MaxInputConnections==1)code=0;
            CoTaskMemFree(props);
        }
        config.Reset();rt.Reset();apo.Reset();f.Reset();
        if(unload()!=S_OK)code=1;
    }
    if(code==0){
        ComPtr<IClassFactory> f;ComPtr<IAudioProcessingObject> system;
        ComPtr<IAudioSystemEffects> effects;ComPtr<IAudioSystemEffects2> effects2;ComPtr<IAudioSystemEffects3> effects3;ComPtr<ILjeqTrialControl> private_control;ComPtr<IAudioProcessingObjectNotifications> notifications;
        if(FAILED(get(CLSID_LJEQ_System,IID_PPV_ARGS(f.GetAddressOf())))||
           FAILED(f->CreateInstance(nullptr,IID_PPV_ARGS(system.GetAddressOf())))||
           FAILED(system.As(&effects))||FAILED(system.As(&effects2))||FAILED(system.As(&effects3))||FAILED(system.As(&notifications))||system.As(&private_control)!=E_NOINTERFACE||
           system->Initialize(0,nullptr)!=E_POINTER)code=1;
        if(code==0){
            LPGUID ids=nullptr;UINT effect_count=99;
            AUDIO_SYSTEMEFFECT* list=nullptr;
            if(effects2->GetEffectsList(&ids,&effect_count,nullptr)!=E_UNEXPECTED||ids||effect_count)code=1;
            effect_count=99;
            if(effects3->GetControllableSystemEffectsList(&list,&effect_count,nullptr)!=E_UNEXPECTED||list||effect_count)code=1;
            if(effects3->GetControllableSystemEffectsList(nullptr,&effect_count,nullptr)!=E_POINTER||
               effects3->SetAudioSystemEffectState(LJEQ_EQUALIZER_EFFECT,AUDIO_SYSTEMEFFECT_STATE_OFF)!=E_NOTIMPL)code=1;
            CoTaskMemFree(ids);CoTaskMemFree(list);
            APOInitSystemEffects3 init3{};init3.APOInit.cbSize=sizeof(init3);init3.APOInit.clsid=CLSID_LJEQ_System;
            if(system->Initialize(sizeof(init3),reinterpret_cast<BYTE*>(&init3))!=E_INVALIDARG)code=1;
            APO_NOTIFICATION_DESCRIPTOR* descriptors=nullptr;DWORD count=99;
            if(notifications->GetApoNotificationRegistrationInfo(&descriptors,&count)!=S_OK||descriptors||count)code=1;
            notifications->HandleNotification(nullptr);
            APOInitSystemEffects2 init{};init.APOInit.cbSize=sizeof(init);init.APOInit.clsid=CLSID_LJEQ_Trial;
            if(system->Initialize(sizeof(init),reinterpret_cast<BYTE*>(&init))!=E_INVALIDARG)code=1;
            init.APOInit.clsid=CLSID_LJEQ_System; // No endpoint collection must be rejected.
            if(system->Initialize(sizeof(init),reinterpret_cast<BYTE*>(&init))!=E_INVALIDARG)code=1;
            APO_REG_PROPERTIES* props=nullptr;
            if(FAILED(system->GetRegistrationProperties(&props))||!props||props->clsid!=CLSID_LJEQ_System)code=1;
            else if(argc==3&&!matches_inf(*props,argv[2])){std::cerr<<"FAIL: INF and SDK registration properties differ\n";code=1;}
            else if(argc==3)std::cout<<"OK: INF registration matches SDK COM properties\n";
            CoTaskMemFree(props);
        }
        notifications.Reset();private_control.Reset();effects3.Reset();effects2.Reset();effects.Reset();system.Reset();f.Reset();
        if(unload()!=S_OK)code=1;
    }
    if(GetModuleHandleW(L"ljeq_native.dll"))code=1;
    FreeLibrary(dll);
    std::cout<<(code?"FAIL":"OK")<<" COM factory, initialization, interfaces, properties, unload\n";
    return code;
}
