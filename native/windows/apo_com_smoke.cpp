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
using Microsoft::WRL::ComPtr;
int wmain(int argc,wchar_t** argv){
    if(argc!=2)return 2;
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
