#pragma once
// The sound before the system effects: Windows "process loopback" of every
// application except Studio itself. It only reads; nothing is played, routed
// or changed. Needs Windows 10 2004 or later; otherwise the meter stays empty.
#include "live_route.hpp"
#include <ljeq/live_ab.hpp>
#include <ljeq/input_analysis.hpp>
#include <audioclient.h>
#include <mmdeviceapi.h>
#include <objidl.h>
#include <algorithm>
#include <atomic>
#include <cstring>
#include <mutex>
#include <new>
#include <span>
#include <thread>
#include <vector>

namespace studio_ui {
namespace input_detail {
// Same layout as AUDIOCLIENT_ACTIVATION_PARAMS in the Windows 10 2004 SDK.
// Declared here so that every supported SDK builds the same code.
struct ActivationParams {
    int type;                 // 1: process loopback.
    DWORD process_id;
    int mode;                 // 1: every process except this tree.
};
static_assert(sizeof(ActivationParams)==12);
inline constexpr wchar_t virtual_loopback[]=L"VAD\\Process_Loopback";
// Completion of the asynchronous activation. Agile, as Windows requires.
class Activation final:public IActivateAudioInterfaceCompletionHandler,public IAgileObject {
    LONG references=1;
    HANDLE done;
    ~Activation(){if(done)CloseHandle(done);}
public:
    Activation():done(CreateEventW(nullptr,TRUE,FALSE,nullptr)){}
    HANDLE event()const noexcept {return done;}
    ULONG STDMETHODCALLTYPE AddRef() override {return static_cast<ULONG>(InterlockedIncrement(&references));}
    ULONG STDMETHODCALLTYPE Release() override {
        const auto left=InterlockedDecrement(&references);
        if(!left)delete this;
        return static_cast<ULONG>(left);
    }
    HRESULT STDMETHODCALLTYPE QueryInterface(REFIID id,void** out) override {
        if(!out)return E_POINTER;
        if(id==__uuidof(IUnknown)||id==__uuidof(IActivateAudioInterfaceCompletionHandler))
            *out=static_cast<IActivateAudioInterfaceCompletionHandler*>(this);
        else if(id==__uuidof(IAgileObject))*out=static_cast<IAgileObject*>(this);
        else{*out=nullptr;return E_NOINTERFACE;}
        AddRef();return S_OK;
    }
    HRESULT STDMETHODCALLTYPE ActivateCompleted(IActivateAudioInterfaceAsyncOperation*) override {
        SetEvent(done);return S_OK;
    }
};
inline HRESULT activate(live_detail::ComPtr<IAudioClient>& out,const std::stop_token& token){
    using Start=HRESULT(WINAPI*)(LPCWSTR,REFIID,PROPVARIANT*,IActivateAudioInterfaceCompletionHandler*,IActivateAudioInterfaceAsyncOperation**);
    const auto library=GetModuleHandleW(L"mmdevapi.dll")?GetModuleHandleW(L"mmdevapi.dll"):
        LoadLibraryExW(L"mmdevapi.dll",nullptr,LOAD_LIBRARY_SEARCH_SYSTEM32);
    if(!library)return E_NOTIMPL;
    const auto start=reinterpret_cast<Start>(reinterpret_cast<void*>(GetProcAddress(library,"ActivateAudioInterfaceAsync")));
    if(!start)return E_NOTIMPL;
    ActivationParams params{1,GetCurrentProcessId(),1};
    PROPVARIANT value{};
    value.vt=VT_BLOB;value.blob.cbSize=sizeof(params);value.blob.pBlobData=reinterpret_cast<BYTE*>(&params);
    // A plain pointer: MSVC's ComPtr cannot wrap a final class.
    const auto handler=new(std::nothrow) Activation();
    if(!handler)return E_OUTOFMEMORY;
    const struct Drop{Activation* owner;~Drop(){owner->Release();}}drop{handler};
    if(!handler->event())return E_OUTOFMEMORY;
    live_detail::ComPtr<IActivateAudioInterfaceAsyncOperation> operation;
    auto hr=start(virtual_loopback,__uuidof(IAudioClient),&value,handler,operation.GetAddressOf());
    if(FAILED(hr))return hr;
    // The window waits for this thread when it stops: leave promptly.
    for(unsigned waited=0;WaitForSingleObject(handler->event(),20)!=WAIT_OBJECT_0;waited+=20){
        if(token.stop_requested())return E_ABORT;
        if(waited>=3000)return HRESULT_FROM_WIN32(ERROR_TIMEOUT);
    }
    HRESULT result=E_FAIL;
    live_detail::ComPtr<IUnknown> unknown;
    hr=operation->GetActivateResult(&result,unknown.GetAddressOf());
    if(FAILED(hr))return hr;
    if(FAILED(result))return result;
    return unknown?unknown.As(&out):E_NOINTERFACE;
}
}

// One owner (the UI thread). Readings are copies taken under a lock.
class InputMonitor {
    std::mutex mutex;
    ljeq::StudioSession::Reading latest{};
    std::atomic<std::shared_ptr<ljeq::LiveAB>> comparison;
    std::atomic<bool> spectrum_enabled{false};
    std::atomic<HRESULT> state{E_PENDING};
    std::atomic<bool> finished{true};
    std::jthread worker;
    unsigned rate=0;
    ULONGLONG retry_at=0;
    void publish(const ljeq::StudioSession::Reading& value){std::lock_guard lock(mutex);latest=value;}
    HRESULT capture(unsigned hz,std::stop_token token){
        using namespace live_detail;
        ComPtr<IAudioClient> client;
        HRESULT hr=E_FAIL;
        WAVEFORMATEX format{};
        format.wFormatTag=3; // IEEE float
        format.nChannels=2;format.nSamplesPerSec=hz;format.wBitsPerSample=32;
        format.nBlockAlign=8;format.nAvgBytesPerSec=hz*8;
        Event ready;if(!ready.value)return E_FAIL;
        // Some Windows builds reject the conversion flag here: try both ways,
        // each time with a freshly activated client.
        for(const DWORD convert:{DWORD(0x80000000u) /* AUTOCONVERTPCM */,DWORD(0)}){
            client.Reset();
            hr=input_detail::activate(client,token);if(FAILED(hr))return hr;
            hr=client->Initialize(AUDCLNT_SHAREMODE_SHARED,
                AUDCLNT_STREAMFLAGS_LOOPBACK|AUDCLNT_STREAMFLAGS_EVENTCALLBACK|convert,
                2000000,0,&format,nullptr);
            if(SUCCEEDED(hr))break;
        }
        if(FAILED(hr))return hr;
        hr=client->SetEventHandle(ready.value);if(FAILED(hr))return hr;
        ComPtr<IAudioCaptureClient> packets;
        hr=client->GetService(IID_PPV_ARGS(packets.GetAddressOf()));if(FAILED(hr))return hr;
        auto analysis=std::make_unique<ljeq::InputAnalysis>();
        if(!analysis->start(hz))return E_FAIL;
        std::vector<float> pcm(std::size_t(LJEQ_MAX_BLOCK_FRAMES)*2);
        hr=client->Start();if(FAILED(hr))return hr;
        struct Stop{IAudioClient* client;~Stop(){client->Stop();}}stop{client.Get()};
        state.store(S_OK);
        auto last_packet=GetTickCount64(),last_publish=last_packet;
        while(!token.stop_requested()){
            const auto event=WaitForSingleObject(ready.value,20);
            if(event==WAIT_FAILED)return HRESULT_FROM_WIN32(GetLastError());
            const auto now=GetTickCount64();
            for(unsigned packet=0;packet<64;++packet){
                UINT32 available=0;hr=packets->GetNextPacketSize(&available);
                if(FAILED(hr))return hr;
                if(!available)break;
                BYTE* data=nullptr;UINT32 frames=0;DWORD flags=0;
                hr=packets->GetBuffer(&data,&frames,&flags,nullptr,nullptr);
                if(hr==AUDCLNT_S_BUFFER_EMPTY)break;
                if(FAILED(hr))return hr;
                const bool silent=(flags&AUDCLNT_BUFFERFLAGS_SILENT)!=0||!data;
                const auto pair=comparison.load();
                const bool analyze=spectrum_enabled.load(std::memory_order_relaxed);
                const bool gap=(flags&AUDCLNT_BUFFERFLAGS_DATA_DISCONTINUITY)!=0||now-last_packet>250;
                for(unsigned at=0;at<frames;){
                    const auto n=std::min<unsigned>(frames-at,LJEQ_MAX_BLOCK_FRAMES);
                    auto samples=std::span<float>(pcm).first(std::size_t(n)*2);
                    if(silent)std::fill(samples.begin(),samples.end(),0.f);
                    else std::memcpy(samples.data(),data+std::size_t(at)*8,samples.size_bytes());
                    analysis->push(samples,analyze,!at&&gap);
                    if(pair)pair->push(samples,hz,!at&&gap);
                    at+=n;
                }
                hr=packets->ReleaseBuffer(frames);if(FAILED(hr))return hr;
                if(frames)last_packet=now;
            }
            if(now-last_publish>=45){
                publish(now-last_packet>250?ljeq::StudioSession::Reading{}:analysis->read());
                last_publish=now;
            }
        }
        return S_OK;
    }
public:
    InputMonitor()=default;
    InputMonitor(const InputMonitor&)=delete;
    InputMonitor& operator=(const InputMonitor&)=delete;
    ~InputMonitor(){stop();}
    void compare(std::shared_ptr<ljeq::LiveAB> pair){comparison.store(std::move(pair));}
    bool running()const noexcept {return worker.joinable()&&!finished.load();}
    HRESULT status()const noexcept {return state.load();}
    ljeq::StudioSession::Reading read(){
        if(!running())return {};
        std::lock_guard lock(mutex);return latest;
    }
    // Start, keep or restart the capture at the output rate. A failure is
    // retried every few seconds, never in a tight loop.
    void keep(unsigned hz,ULONGLONG now,bool spectrum){
        spectrum_enabled.store(spectrum,std::memory_order_relaxed);
        if(hz<44100||hz>192000){stop();return;}
        if(running()&&rate==hz)return;
        if(!running()&&worker.joinable()&&rate==hz&&now<retry_at)return;
        stop();
        rate=hz;retry_at=now+10000;
        state.store(E_PENDING);finished.store(false);
        try{
            worker=std::jthread([this,hz](std::stop_token token){
                {
                    live_detail::Apartment apartment;
                    HRESULT hr=apartment.hr;
                    try{if(SUCCEEDED(hr))hr=capture(hz,token);}
                    catch(...){hr=E_FAIL;}
                    state.store(hr);
                }
                publish({});finished.store(true);
            });
        }catch(...){finished.store(true);state.store(E_FAIL);}
    }
    void stop(){
        if(!worker.joinable()&&!rate)return;
        compare({});
        if(worker.joinable()){worker.request_stop();worker.join();}
        finished.store(true);rate=0;retry_at=0;
        publish({});
    }
};
}
