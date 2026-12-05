// SDK test with synthetic PCM, explicit DLL loading and a minimal test media type.
// No registry, real devices or service activation.
#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>
#include <audioenginebaseapo.h>
#include <audiomediatype.h>
#include <wrl/client.h>
#include "apo_trial_id.hpp"
#include "apo_trial_control.hpp"
#include <ljeq/stereo_wire.hpp>
#include <cmath>
#include <numbers>
#include <array>
#include <atomic>
#include <iostream>
#include <new>
using Microsoft::WRL::ComPtr;
namespace {
class Media final:public IAudioMediaType {
    std::atomic<ULONG> refs{1};
    WAVEFORMATEX fmt{};
public:
    explicit Media(DWORD rate,WORD channels,WORD tag=3){
        fmt.wFormatTag=tag;fmt.nChannels=channels;fmt.nSamplesPerSec=rate;
        fmt.wBitsPerSample=32;fmt.nBlockAlign=channels*4;fmt.nAvgBytesPerSec=rate*fmt.nBlockAlign;
    }
    HRESULT STDMETHODCALLTYPE QueryInterface(REFIID iid,void** out) override{
        if(!out)return E_POINTER;*out=nullptr;if(iid!=__uuidof(IUnknown)&&iid!=__uuidof(IAudioMediaType))return E_NOINTERFACE;
        *out=static_cast<IAudioMediaType*>(this);AddRef();return S_OK;
    }
    ULONG STDMETHODCALLTYPE AddRef() override{return ++refs;}
    ULONG STDMETHODCALLTYPE Release() override{auto n=--refs;if(!n)delete this;return n;}
    const WAVEFORMATEX* STDMETHODCALLTYPE GetAudioFormat() override{return &fmt;}
    HRESULT STDMETHODCALLTYPE IsCompressedFormat(BOOL* value) override{if(!value)return E_POINTER;*value=FALSE;return S_OK;}
    HRESULT STDMETHODCALLTYPE IsEqual(IAudioMediaType*,DWORD* flags) override{if(flags)*flags=0;return E_NOTIMPL;}
    HRESULT STDMETHODCALLTYPE GetUncompressedAudioFormat(UNCOMPRESSEDAUDIOFORMAT*) override{return E_NOTIMPL;}
};
using GetFactory=HRESULT(WINAPI*)(REFCLSID,REFIID,void**);
bool test(GetFactory get){
    ComPtr<IClassFactory> factory;ComPtr<IAudioProcessingObject> apo;
    ComPtr<IAudioProcessingObjectRT> rt;ComPtr<IAudioProcessingObjectConfiguration> cfg;
    ComPtr<ILjeqTrialControl> control;
    if(FAILED(get(CLSID_LJEQ_Trial,IID_PPV_ARGS(factory.GetAddressOf())))||
       FAILED(factory->CreateInstance(nullptr,IID_PPV_ARGS(apo.GetAddressOf())))||
       FAILED(apo.As(&rt))||FAILED(apo.As(&cfg))||FAILED(apo.As(&control))||FAILED(apo->Initialize(0,nullptr)))return false;
    ComPtr<IAudioMediaType> fmt,other;
    fmt.Attach(new(std::nothrow) Media(48000,2));other.Attach(new(std::nothrow) Media(44100,2));
    if(!fmt||!other)return false;
    ComPtr<IAudioMediaType> supported;
    if(FAILED(apo->IsInputFormatSupported(fmt.Get(),fmt.Get(),supported.GetAddressOf()))||supported.Get()!=fmt.Get())return false;
    supported.Reset();
    if(apo->IsInputFormatSupported(other.Get(),fmt.Get(),supported.GetAddressOf())!=APOERR_FORMAT_NOT_SUPPORTED||supported)return false;
    std::array<float,960> x{},y{};x[0]=.25f;x[1]=-.5f;
    APO_CONNECTION_DESCRIPTOR a{},b{};
    a.pBuffer=reinterpret_cast<UINT_PTR>(x.data());b.pBuffer=reinterpret_cast<UINT_PTR>(y.data());
    a.u32MaxFrameCount=b.u32MaxFrameCount=480;a.pFormat=b.pFormat=fmt.Get();
    a.u32Signature=b.u32Signature=APO_CONNECTION_DESCRIPTOR_SIGNATURE;
    APO_CONNECTION_DESCRIPTOR* in_desc[]={&a};APO_CONNECTION_DESCRIPTOR* out_desc[]={&b};
    if(FAILED(cfg->LockForProcess(1,in_desc,1,out_desc)))return false;
    bool ok=true;UINT32 channels=0;ok=ok&&SUCCEEDED(apo->GetInputChannelCount(&channels))&&channels==2;
    APO_CONNECTION_PROPERTY in{},out{};
    in.pBuffer=a.pBuffer;out.pBuffer=b.pBuffer;
    in.u32Signature=out.u32Signature=APO_CONNECTION_PROPERTY_SIGNATURE;
    in.u32ValidFrameCount=480;in.u32BufferFlags=BUFFER_VALID;
    APO_CONNECTION_PROPERTY* inputs[]={&in};APO_CONNECTION_PROPERTY* outputs[]={&out};
    rt->APOProcess(1,inputs,1,outputs);
    ok=ok&&out.u32ValidFrameCount==480&&out.u32BufferFlags==BUFFER_VALID&&x==y;
    in.u32BufferFlags=BUFFER_SILENT;in.pBuffer=0;
    rt->APOProcess(1,inputs,1,outputs);
    ok=ok&&out.u32BufferFlags==BUFFER_SILENT&&out.u32ValidFrameCount==480;
    in.pBuffer=a.pBuffer;in.u32BufferFlags=BUFFER_VALID;in.u32ValidFrameCount=481;
    rt->APOProcess(1,inputs,1,outputs);
    ok=ok&&out.u32BufferFlags==BUFFER_INVALID&&out.u32ValidFrameCount==0;
    ok=SUCCEEDED(apo->Reset())&&ok;
    // Exercise the public COM processing path with actual non-silent PCM.
    // Exactly ten periods per block at 1 kHz, 48 kHz sample rate.
    in.u32ValidFrameCount=480;in.u32BufferFlags=BUFFER_VALID;
    for(unsigned i=0;i<480;++i){x[2*i]=float(.1*std::sin(2*std::numbers::pi*i/48.));x[2*i+1]=-.5f*x[2*i];}
    auto measure=[&](){
        for(unsigned i=0;i<60;++i)rt->APOProcess(1,inputs,1,outputs);
        if(out.u32BufferFlags!=BUFFER_VALID||out.u32ValidFrameCount!=480)return 999.;
        double before=0,after=0;
        for(unsigned i=0;i<480;++i){before+=double(x[2*i])*x[2*i];after+=double(y[2*i])*y[2*i];
            if(std::abs(y[2*i+1]+.5f*y[2*i])>1e-6)return 999.;}
        return 10*std::log10(after/before);
    };
    ljeq_settings_v1 settings{};if(ljeq_defaults(&settings,sizeof(settings))!=LJEQ_OK)return false;
    settings.count=16;settings.bands[3].hz=1000;settings.bands[3].gain_db=-9;
    ljeq::wire::Bytes packet{};
    const auto size=static_cast<UINT32>(ljeq::wire::encode(settings,1,packet));
    UINT64 sequence=0;
    ok=ok&&std::abs(measure())<.01&&size&&SUCCEEDED(control->SubmitProfile(size,packet.data()))&&
        SUCCEEDED(control->GetAcceptedSequence(&sequence))&&sequence==1&&
        control->SubmitProfile(size,packet.data())==E_INVALIDARG&&std::abs(measure()+9)<.02;
    settings.bands[3].gain_db=6;
    const auto next=static_cast<UINT32>(ljeq::wire::encode(settings,2,packet));
    packet[next-1]^=1;ok=ok&&control->SubmitProfile(next,packet.data())==E_INVALIDARG;
    packet[next-1]^=1;
    UINT64 processed=0;
    ok=ok&&SUCCEEDED(control->GetProcessedSequence(&processed))&&processed==1;
    ok=ok&&SUCCEEDED(control->SubmitProfile(next,packet.data()))&&
        SUCCEEDED(control->GetProcessedSequence(&processed))&&processed==1&&
        std::abs(measure()-6)<.02&&SUCCEEDED(control->GetProcessedSequence(&processed))&&processed==2;
    ok=ok&&SUCCEEDED(apo->Reset())&&SUCCEEDED(control->GetProcessedSequence(&processed))&&processed==0&&
        std::abs(measure()-6)<.02&&SUCCEEDED(control->GetProcessedSequence(&processed))&&processed==2;
    ok=SUCCEEDED(cfg->UnlockForProcess())&&ok;
    ok=ok&&control->SubmitProfile(next,packet.data())==E_UNEXPECTED;
    ok=ok&&SUCCEEDED(cfg->LockForProcess(1,in_desc,1,out_desc))&&std::abs(measure()-6)<.02&&
        SUCCEEDED(control->GetProcessedSequence(&processed))&&processed==2;
    auto second=settings;settings.bands[3].gain_db=-9;second.bands[3].gain_db=6;
    ljeq::wire::StereoBytes stereo{};
    const auto stereo_size=static_cast<UINT32>(ljeq::wire::encode_stereo(LJEQ_EQ_LR,settings,second,3,stereo));
    auto split_measure=[&](){
        for(unsigned i=0;i<60;++i)rt->APOProcess(1,inputs,1,outputs);
        double il=0,ir=0,ol=0,orr=0;
        for(unsigned i=0;i<480;++i){il+=double(x[2*i])*x[2*i];ir+=double(x[2*i+1])*x[2*i+1];ol+=double(y[2*i])*y[2*i];orr+=double(y[2*i+1])*y[2*i+1];}
        return out.u32BufferFlags==BUFFER_VALID&&std::abs(10*std::log10(ol/il)+9)<.02&&std::abs(10*std::log10(orr/ir)-6)<.02;
    };
    ok=ok&&stereo_size&&SUCCEEDED(control->SubmitProfile(stereo_size,stereo.data()))&&split_measure()&&
        SUCCEEDED(control->GetProcessedSequence(&processed))&&processed==3;
    ok=ok&&control->SubmitProfile(stereo_size,stereo.data())==E_INVALIDARG;
    ok=ok&&SUCCEEDED(apo->Reset())&&split_measure()&&SUCCEEDED(control->GetProcessedSequence(&processed))&&processed==3;
    ok=ok&&SUCCEEDED(cfg->UnlockForProcess())&&SUCCEEDED(cfg->LockForProcess(1,in_desc,1,out_desc))&&split_measure();
    ok=ok&&SUCCEEDED(control->GetProcessedSequence(&processed))&&processed==3;
    return SUCCEEDED(cfg->UnlockForProcess())&&ok;
}
}
int wmain(int argc,wchar_t** argv){
    if(argc!=2)return 2;
    HMODULE dll=LoadLibraryExW(argv[1],nullptr,LOAD_LIBRARY_SEARCH_DLL_LOAD_DIR|LOAD_LIBRARY_SEARCH_SYSTEM32);
    if(!dll)return 1;
    auto get=reinterpret_cast<GetFactory>(GetProcAddress(dll,"DllGetClassObject"));
    auto unload=reinterpret_cast<HRESULT(WINAPI*)()>(GetProcAddress(dll,"DllCanUnloadNow"));
    const bool ok=get&&unload&&test(get)&&unload()==S_OK;
    FreeLibrary(dll);std::cout<<(ok?"OK":"FAIL")<<" SDK PCM format, live gain changes, rejected replay/corruption, reset and relock\n";return ok?0:1;
}
