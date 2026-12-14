// Opt-in SDK trial. No driver installation, default-device changes, loopback or recording.
#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>
#include <mmdeviceapi.h>
#include <audioclient.h>
#include <functiondiscoverykeys_devpkey.h>
#include <propsys.h>
#include <wrl/client.h>
#include <conio.h>
#include <cwctype>
#include <iostream>
#include <memory>
#include <string>
#include <ljeq/route_policy.hpp>
#include <ljeq/stream_bridge.hpp>
#include <ljeq/stream_watchdog.hpp>
using Microsoft::WRL::ComPtr;
namespace {
struct Apartment {
    HRESULT hr=CoInitializeEx(nullptr,COINIT_MULTITHREADED);
    ~Apartment(){if(SUCCEEDED(hr))CoUninitialize();}
};
struct TaskFree {void operator()(void* p)const noexcept{CoTaskMemFree(p);}};
struct Event {
    HANDLE value=CreateEventW(nullptr,FALSE,FALSE,nullptr);
    ~Event(){if(value)CloseHandle(value);}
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
// Stop render first, including on partial initialization or early error.
struct StopGuard {
    Stream& input;Stream& output;
    ~StopGuard(){output.stop();input.stop();}
};
const wchar_t* fault_name(ljeq::StreamFault f){
    switch(f){
    case ljeq::StreamFault::capture_stalled:return L"capture stalled";
    case ljeq::StreamFault::render_stalled:return L"render stalled";
    case ljeq::StreamFault::excessive_underrun:return L"excessive underrun";
    case ljeq::StreamFault::overflow:return L"buffer overflow";
    case ljeq::StreamFault::device_lost:return L"endpoint unavailable";
    case ljeq::StreamFault::clock_regressed:return L"clock regressed";
    default:return L"none";
    }
}
bool known_virtual(std::wstring name){
    for(auto& c:name)c=static_cast<wchar_t>(std::towlower(c));
    return name.find(L"vb-audio")!=std::wstring::npos||name.find(L"vb audio")!=std::wstring::npos||name.find(L"cable output")!=std::wstring::npos||name.find(L"cable input")!=std::wstring::npos;
}
HRESULT inspect(IMMDeviceEnumerator* en,const wchar_t* id,EDataFlow requested,Stream& s){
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
    if(raw->cbSize>4096||!ljeq::parse_wave_format(std::span<const std::uint8_t>(reinterpret_cast<const std::uint8_t*>(raw),18u+raw->cbSize),f))return E_INVALIDARG;
    s.info.mix=f;return S_OK;
}
HRESULT initialize(Stream& s){
    if(!s.ready.value)return E_FAIL;
    HRESULT hr=s.client->Initialize(AUDCLNT_SHAREMODE_SHARED,AUDCLNT_STREAMFLAGS_EVENTCALLBACK,0,0,s.format.get(),nullptr);if(FAILED(hr))return hr;
    hr=s.client->SetEventHandle(s.ready.value);if(FAILED(hr))return hr;
    hr=s.client->GetBufferSize(&s.capacity);if(FAILED(hr))return hr;
    return s.capacity>0&&s.capacity<=LJEQ_MAX_BLOCK_FRAMES?S_OK:E_INVALIDARG;
}
template<std::size_t Channels>
HRESULT trial(Stream& input,Stream& output){
    ljeq_settings_v1 settings{};if(ljeq_defaults(&settings,sizeof(settings))!=LJEQ_OK)return E_FAIL;
    settings.preamp_db=-6;settings.bands[6].gain_db=-6;
    ljeq_engine* raw=nullptr;
    if(ljeq_create(input.info.mix->rate,Channels,&settings,&raw)!=LJEQ_OK)return E_FAIL;
    std::unique_ptr<ljeq_engine,decltype(&ljeq_destroy)> engine(raw,ljeq_destroy);
    // Single event worker owns both capture and render; use adaptive mode only for this two-endpoint route.
    const auto target=std::clamp<std::size_t>(input.info.mix->rate/50,128,4096);
    auto bridge=std::make_unique<ljeq::StreamBridge<Channels,true>>(engine.get(),*input.info.mix,*output.info.mix,target);
    if(!bridge->ready())return E_INVALIDARG;
    HRESULT hr=initialize(input);if(FAILED(hr))return hr;
    hr=initialize(output);if(FAILED(hr))return hr;
    ComPtr<IAudioCaptureClient> capture;ComPtr<IAudioRenderClient> render;
    hr=input.client->GetService(IID_PPV_ARGS(capture.GetAddressOf()));if(FAILED(hr))return hr;
    hr=output.client->GetService(IID_PPV_ARGS(render.GetAddressOf()));if(FAILED(hr))return hr;
    BYTE* first=nullptr;hr=render->GetBuffer(output.capacity,&first);if(FAILED(hr))return hr;
    hr=render->ReleaseBuffer(output.capacity,AUDCLNT_BUFFERFLAGS_SILENT);if(FAILED(hr))return hr;
    StopGuard guard{input,output};
    hr=input.start();if(FAILED(hr))return hr;
    hr=output.start();if(FAILED(hr))return hr;
    const HANDLE events[]={input.ready.value,output.ready.value};
    const auto started=GetTickCount64(),deadline=started+30000;
    ljeq::StreamWatchdog watchdog(started,2000,input.info.mix->rate/2);
    auto last_device_check=started;
    unsigned discontinuities=0;bool dirty=false,first_packet=true;
    while(GetTickCount64()<deadline){
        const auto now=GetTickCount64();
        const auto counters=bridge->playback_stats();
        if(now-last_device_check>=250){
            DWORD a=0,b=0;
            if(FAILED(input.device->GetState(&a))||FAILED(output.device->GetState(&b))||a!=DEVICE_STATE_ACTIVE||b!=DEVICE_STATE_ACTIVE)watchdog.fail(ljeq::StreamFault::device_lost);
            last_device_check=now;
        }
        if(watchdog.check(now,counters.missing_frames,counters.dropped_frames)!=ljeq::StreamFault::none)break;
        if(_kbhit()){
            const int key=_getch();
            if(key==27)break;
            if(key=='-'||key=='+'||key=='0'){
                double& gain=settings.bands[6].gain_db;
                gain=key=='0'?0:std::clamp(gain+(key=='-'?-1.:1.),-12.,0.);dirty=true;
            }
        }
        if(dirty){const auto status=ljeq_submit(engine.get(),&settings);if(status==LJEQ_OK)dirty=false;else if(status!=LJEQ_BUSY)return E_FAIL;}
        const DWORD event=WaitForMultipleObjects(2,events,FALSE,100);
        if(event==WAIT_TIMEOUT)continue;
        if(event==WAIT_FAILED)return HRESULT_FROM_WIN32(GetLastError());
        if(event==WAIT_OBJECT_0){
            for(unsigned packet=0;packet<8;++packet){
                UINT32 available=0;hr=capture->GetNextPacketSize(&available);if(FAILED(hr))return hr;if(!available)break;
                BYTE* data=nullptr;UINT32 frames=0;DWORD flags=0;
                hr=capture->GetBuffer(&data,&frames,&flags,nullptr,nullptr);if(FAILED(hr))return hr;
                if(hr==AUDCLNT_S_BUFFER_EMPTY)break;
                const bool silent=(flags&AUDCLNT_BUFFERFLAGS_SILENT)!=0;
                if(!first_packet&&(flags&AUDCLNT_BUFFERFLAGS_DATA_DISCONTINUITY))++discontinuities;
                first_packet=false;
                bool accepted=false;
                if(frames<=LJEQ_MAX_BLOCK_FRAMES&&(silent||data)){
                    const auto bytes=silent?std::span<const std::uint8_t>{}:std::span<const std::uint8_t>(data,static_cast<std::size_t>(frames)*input.info.mix->frame_bytes);
                    accepted=bridge->push(bytes,frames,silent);
                }
                hr=capture->ReleaseBuffer(frames);if(FAILED(hr))return hr;
                if(!accepted){watchdog.fail(bridge->stats().dropped_frames?ljeq::StreamFault::overflow:ljeq::StreamFault::device_lost);break;}
                watchdog.captured(GetTickCount64(),frames);
            }
        }else if(event==WAIT_OBJECT_0+1){
            UINT32 padding=0;hr=output.client->GetCurrentPadding(&padding);if(FAILED(hr))return hr;
            if(padding>output.capacity)return E_FAIL;const UINT32 n=output.capacity-padding;if(!n)continue;
            BYTE* data=nullptr;hr=render->GetBuffer(n,&data);if(FAILED(hr))return hr;
            const auto status=data?bridge->pull(std::span<std::uint8_t>(data,static_cast<std::size_t>(n)*output.info.mix->frame_bytes),n):LJEQ_INVALID;
            hr=render->ReleaseBuffer(n,status<0?AUDCLNT_BUFFERFLAGS_SILENT:0);if(FAILED(hr))return hr;
            if(status<0)return E_FAIL;
            watchdog.rendered(GetTickCount64(),n);
        }else return E_FAIL;
    }
    // Stop both streams before reporting; no callback runs after this function.
    const auto render_stop=output.stop(),capture_stop=input.stop();
    if(FAILED(render_stop))return render_stop;if(FAILED(capture_stop))return capture_stop;
    const auto stats=bridge->playback_stats();ljeq_meter_v1 meter{};const auto measured=ljeq_meter_read(engine.get(),&meter,sizeof(meter));
    std::wcout<<L"Trial stopped. Dropped frames: "<<stats.dropped_frames<<L"; missing frames: "<<stats.missing_frames<<L"; discontinuities: "<<discontinuities<<L"\n";
    std::wcout<<L"Final clock correction: "<<stats.correction_ppm<<L" ppm; queued frames: "<<stats.queued_frames<<L"\n";
    if(measured==LJEQ_OK)std::wcout<<L"DSP frames: "<<meter.frames<<L"; clipped/invalid blocks: "<<meter.clip_blocks<<L"\n";
    if(watchdog.status()!=ljeq::StreamFault::none){std::wcerr<<L"Stopped safely: "<<fault_name(watchdog.status())<<L". Reinspect the selected devices and explicitly restart.\n";return E_FAIL;}
    return S_OK;
}
}
int wmain(int argc,wchar_t** argv){
    if(argc!=3){std::wcout<<L"Usage: ljeq_stream_trial <capture-endpoint-id> <render-endpoint-id>\nUse ljeq_endpoint_probe to list IDs. No stream opened.\n";return 2;}
    Apartment apartment;if(FAILED(apartment.hr))return 1;
    ComPtr<IMMDeviceEnumerator> en;
    HRESULT hr=CoCreateInstance(__uuidof(MMDeviceEnumerator),nullptr,CLSCTX_ALL,IID_PPV_ARGS(en.GetAddressOf()));if(FAILED(hr))return 1;
    Stream input,output;
    hr=inspect(en.Get(),argv[1],eCapture,input);if(SUCCEEDED(hr))hr=inspect(en.Get(),argv[2],eRender,output);
    if(FAILED(hr)){std::wcerr<<L"Endpoint rejected: 0x"<<std::hex<<hr<<L"\n";return 1;}
    if(!known_virtual(input.info.name)||known_virtual(output.info.name)){std::wcerr<<L"Trial accepts a recognized VB-CABLE capture endpoint and separately selected physical output only.\n";return 1;}
    std::wcout<<L"Input: "<<input.info.name<<L"\nOutput: "<<output.info.name<<L"\nConfirm cable input, physical output, low volume, and no direct monitoring.\nType START to enable audio for up to 30 seconds: ";
    std::wstring answer;std::getline(std::wcin,answer);
    if(answer!=L"START")return 0;
    if(ljeq::validate_route(input.info,output.info,true,true)!=ljeq::RouteError::ok){std::wcerr<<L"Route rejected: incompatible endpoint formats or direction.\n";return 1;}
    std::wcout<<L"Esc stops. -/+ adjusts 8 kHz cut between -12 and 0 dB; 0 resets the band. Preamp -6 dB.\n";
    hr=input.info.mix->channels==2?trial<2>(input,output):trial<1>(input,output);
    if(FAILED(hr)){std::wcerr<<L"Stream trial failed: 0x"<<std::hex<<hr<<L"\n";if(hr==AUDCLNT_E_DEVICE_INVALIDATED)std::wcerr<<L"Device removed or reconfigured. No automatic fallback; rerun the probe before restarting.\n";return 1;}
    return 0;
}
