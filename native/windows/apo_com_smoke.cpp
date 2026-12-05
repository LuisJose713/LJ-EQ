// SDK smoke test only. Load explicit local DLL; no registry or audio device access.
#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>
#include <audioenginebaseapo.h>
#include <wrl/client.h>
#include "apo_trial_id.hpp"
#include <iostream>
using Microsoft::WRL::ComPtr;
int wmain(int argc,wchar_t** argv){
    if(argc!=2)return 2;
    HMODULE dll=LoadLibraryExW(argv[1],nullptr,LOAD_LIBRARY_SEARCH_DLL_LOAD_DIR|LOAD_LIBRARY_SEARCH_SYSTEM32);
    if(!dll)return 1;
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
    FreeLibrary(dll);
    std::cout<<(code?"FAIL":"OK")<<" COM factory, initialization, interfaces, properties, unload\n";
    return code;
}
