#pragma once
#include <windows.h>
#include <mmdeviceapi.h>
#include <audioclient.h>
#include <endpointvolume.h>
#include <functiondiscoverykeys_devpkey.h>
#include <propsys.h>
#include <wrl/client.h>
#include <avrt.h>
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
#include <ljeq/cable_playback.hpp>
#include <ljeq/stream_bridge.hpp>
#include <ljeq/stream_watchdog.hpp>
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
// Stop render first, including on partial initialization or early error.
struct StopGuard {
    Stream& input;Stream& output;
    ~StopGuard(){output.stop();input.stop();}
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
inline HRESULT initialize(Stream& s,WAVEFORMATEX* convert_from=nullptr){
    if(!s.ready.value)return E_FAIL;
    // Older MinGW headers omit AUTOCONVERTPCM and SRC_DEFAULT_QUALITY.
    constexpr DWORD convert=0x80000000u|0x08000000u;
    HRESULT hr=s.client->Initialize(AUDCLNT_SHAREMODE_SHARED,AUDCLNT_STREAMFLAGS_EVENTCALLBACK|
        (convert_from?convert:0),0,0,convert_from?convert_from:s.format.get(),nullptr);if(FAILED(hr))return hr;
    hr=s.client->SetEventHandle(s.ready.value);if(FAILED(hr))return hr;
    hr=s.client->GetBufferSize(&s.capacity);if(FAILED(hr))return hr;
    return s.capacity>0&&s.capacity<=LJEQ_MAX_BLOCK_FRAMES?S_OK:E_INVALIDARG;
}

struct EndpointList {
    std::vector<ljeq::Endpoint> devices;
    HRESULT status=S_OK;
};
// The UI may already own a COM apartment. Discovery works in either model.
inline EndpointList endpoints(EDataFlow flow){
    EndpointList result;
    Apartment apartment(COINIT_APARTMENTTHREADED);
    if(FAILED(apartment.hr)&&apartment.hr!=RPC_E_CHANGED_MODE){result.status=apartment.hr;return result;}
    ComPtr<IMMDeviceEnumerator> en;ComPtr<IMMDeviceCollection> list;
    result.status=CoCreateInstance(__uuidof(MMDeviceEnumerator),nullptr,CLSCTX_ALL,IID_PPV_ARGS(en.GetAddressOf()));
    if(FAILED(result.status))return result;
    result.status=en->EnumAudioEndpoints(flow,DEVICE_STATE_ACTIVE,list.GetAddressOf());
    if(FAILED(result.status))return result;
    UINT count=0;
    result.status=list->GetCount(&count);
    if(FAILED(result.status))return result;
    for(UINT i=0;i<count;++i){
        ComPtr<IMMDevice> dev;LPWSTR id=nullptr;
        if(FAILED(list->Item(i,dev.GetAddressOf()))||FAILED(dev->GetId(&id))||!id)continue;
        std::unique_ptr<wchar_t,TaskFree> owned(id);Stream stream;
        // Keep a named endpoint visible when Windows cannot offer a supported mix.
        // validate_route and the worker still require a valid format before opening it.
        inspect(en.Get(),id,flow,stream);
        if(stream.info.name.empty())continue;
        const bool cable=known_virtual(stream.info.name);
        if((flow==eCapture&&cable)||(flow==eRender&&!cable))result.devices.push_back(std::move(stream.info));
    }
    return result;
}
// Follow the render side of VB-CABLE, never the recording level of CABLE
// Output. Change only our stream. Leave the physical master and mute intact.
struct CableVolume {
    ComPtr<IAudioEndpointVolume> master;
    ComPtr<IAudioStreamVolume> stream;
    float applied=-1;
    std::atomic<int>& displayed;
    explicit CableVolume(std::atomic<int>& status):displayed(status){}
    UINT channels=0;
    HRESULT sync(){
        if(!master)return S_OK;
        BOOL muted=TRUE;float scalar=0,db=0;
        const bool ok=SUCCEEDED(master->GetMute(&muted))&&SUCCEEDED(master->GetMasterVolumeLevelScalar(&scalar))&&
                      SUCCEEDED(master->GetMasterVolumeLevel(&db));
        const float gain=ok?ljeq::cable_gain(muted!=FALSE,scalar,db):0.f;
        if(gain!=applied){
            const float levels[]={gain,gain};
            const auto hr=stream->SetAllVolumes(channels,levels);
            if(FAILED(hr))return hr;
            applied=gain;
        }
        // Publish a percentage only after the stream accepted the gain.
        const int level=!ok||!std::isfinite(scalar)||scalar<0||scalar>1||!std::isfinite(db)?
            -1:muted?-2:static_cast<int>(std::lround(scalar*100.f));
        displayed.store(level,std::memory_order_relaxed);
        return ok?S_OK:E_FAIL;
    }
    HRESULT bind(IMMDevice* cable,IAudioClient* output){
        if(!cable)return S_OK;
        auto hr=cable->Activate(__uuidof(IAudioEndpointVolume),CLSCTX_ALL,nullptr,
                                 reinterpret_cast<void**>(master.GetAddressOf()));
        if(FAILED(hr))return hr;
        hr=output->GetService(IID_PPV_ARGS(stream.GetAddressOf()));if(FAILED(hr))return hr;
        hr=stream->GetChannelCount(&channels);if(FAILED(hr)||!channels||channels>2)return E_FAIL;
        return sync();
    }
};
class LiveRoute {
public:
    enum class State {idle,starting,playing,stopped,failed};
private:
    std::atomic<State> state{State::idle};
    std::atomic<HRESULT> error{S_OK};
    std::atomic<unsigned> fault{0};
    std::atomic<uint64_t> dropped{0},missing{0},gaps{0};
    std::mutex reading_mutex;
    std::atomic<bool> visuals_enabled{true};
    ljeq::CablePlayback playback;
    ljeq::RoomControl spatial;
    ljeq::RoomMix requested_room{};
    bool bypass_room=false;
    unsigned route_number=0;
    std::uint32_t input_mask=0;
    void sync_room(const ljeq::AdvancedProfile& profile) noexcept {
        bypass_room=profile.first.bypass||(profile.domain&&profile.second.bypass);
        spatial.publish(bypass_room?ljeq::RoomMix{}:requested_room);
    }
    ljeq::StudioSession::Reading latest{};
    std::jthread worker;
    std::atomic<bool> volume_failed{false};
    std::atomic<int> volume_percent{-1};
    void analyze(ljeq_engine* e,std::stop_token stop,CableVolume& volume){
        Apartment apartment;
        ULONGLONG next_volume=0;
        ljeq::StudioSession::Reading r{};r.running=true;
        bool hidden=false;
        while(!stop.stop_requested()){
            if(volume.master&&GetTickCount64()>=next_volume){
                next_volume=GetTickCount64()+40;
                if(FAILED(apartment.hr)||FAILED(volume.sync())){volume_failed.store(true);return;}
            }
            const bool visible=visuals_enabled.load(std::memory_order_acquire);
            // Volume sync and the continuous loudness history must keep
            // running. On restore, start a fresh FFT after the last hidden PCM.
            if(!visible||hidden){
                const auto skipped=ljeq_spectrum_discard_pending(e);
                r.analysis.spectrum_status=skipped==LJEQ_OK?LJEQ_BUSY:skipped;
                if(!hidden)r.analysis.spectrum={};
            }else for(unsigned i=0;i<8&&!stop.stop_requested();++i){
                ljeq_spectrum_v1 fft{};const auto rc=ljeq_spectrum_poll(e,&fft,sizeof(fft));
                if(rc==LJEQ_BUSY)break;
                r.analysis.spectrum_status=rc;
                if(rc!=LJEQ_OK)break;
                r.analysis.spectrum=fft;++r.analysis.spectra;
            }
            ljeq_loudness_v1 loud{};auto rc=ljeq_loudness_poll(e,&loud,sizeof(loud));
            if(rc!=LJEQ_BUSY){r.analysis.loudness_status=rc;if(rc==LJEQ_OK){r.analysis.loudness=loud;++r.analysis.loudness_updates;}}
            if(!visible){
                hidden=true;
                std::this_thread::sleep_for(std::chrono::milliseconds(10));
                continue;
            }
            hidden=false;
            ljeq_meter_v3 m{};rc=ljeq_meter_read_v3(e,&m,sizeof(m));
            if(rc==LJEQ_OK){r.meter_status=rc;r.meter=m;}
            // Discontinuities/underruns mean this is not a contiguous full-output loudness measurement.
            // Show local readings only after a route fault; never invent integrated values.
            if(gaps.load(std::memory_order_relaxed)||dropped.load(std::memory_order_relaxed)||missing.load(std::memory_order_relaxed))
                r.analysis.loudness.flags&=~(LJEQ_LOUD_I_READY|LJEQ_LOUD_R_READY|LJEQ_LOUD_R_60S);
            {std::lock_guard lock(reading_mutex);if(visuals_enabled.load(std::memory_order_relaxed))latest=r;}
            std::this_thread::sleep_for(std::chrono::milliseconds(10));
        }
    }
template<std::size_t Channels>
HRESULT stream(Stream& input,Stream& output,std::stop_token stop,IMMDevice* master){
    StopSignal cancelled(stop);
    if(!cancelled.get())return E_FAIL;
    if(stop.stop_requested())return S_OK;
    auto* engine=playback.get();
    // Single event worker owns both capture and render; use adaptive mode only for this two-endpoint route.
    const bool convert=input.info.mix->rate!=output.info.mix->rate;
    if(convert)output.info.mix=input.info.mix;
    std::unique_ptr<ljeq::SurroundCapture> surround;
    if(ljeq::surround51(*input.info.mix)){
        if(convert||Channels!=2)return AUDCLNT_E_UNSUPPORTED_FORMAT;
        surround=std::make_unique<ljeq::SurroundCapture>(*input.info.mix);
    }
    HRESULT hr=initialize(input);if(FAILED(hr))return hr;
    hr=initialize(output,convert?input.format.get():nullptr);if(FAILED(hr))return hr;
    using Bridge=ljeq::StreamBridge<Channels,true>;
    const auto target=Bridge::live_target(input.info.mix->rate,input.capacity,output.capacity);
    auto bridge=std::make_unique<Bridge>(engine,*input.info.mix,*output.info.mix,target,surround.get());
    if(!bridge->ready())return E_INVALIDARG;
    std::unique_ptr<ljeq::SpatialRoom> room;
    if constexpr(Channels==2)room=std::make_unique<ljeq::SpatialRoom>(input.info.mix->rate);
    CableVolume volume(volume_percent);
    hr=volume.bind(master,output.client.Get());if(FAILED(hr))return hr;
    volume_failed.store(false);
    ComPtr<IAudioCaptureClient> capture;ComPtr<IAudioRenderClient> render;
    hr=input.client->GetService(IID_PPV_ARGS(capture.GetAddressOf()));if(FAILED(hr))return hr;
    hr=output.client->GetService(IID_PPV_ARGS(render.GetAddressOf()));if(FAILED(hr))return hr;
    BYTE* first=nullptr;hr=render->GetBuffer(output.capacity,&first);if(FAILED(hr))return hr;
    hr=render->ReleaseBuffer(output.capacity,AUDCLNT_BUFFERFLAGS_SILENT);if(FAILED(hr))return hr;
    StopGuard guard{input,output};
    if(stop.stop_requested())return S_OK;
    hr=input.start();if(FAILED(hr))return hr;
    if(stop.stop_requested())return S_OK;
    hr=output.start();if(FAILED(hr))return hr;
    const HANDLE endpoints[]={input.ready.value,output.ready.value};
    ljeq::StreamEventOrder event_order;
    state.store(State::playing,std::memory_order_release);
    std::jthread analyzer([this,e=engine,&volume](std::stop_token token){analyze(e,token,volume);});
    struct Priority {DWORD index=0;HANDLE task=AvSetMmThreadCharacteristicsW(L"Audio",&index);~Priority(){if(task)AvRevertMmThreadCharacteristics(task);}} priority;
    const auto started=GetTickCount64();
    ljeq::StreamWatchdog watchdog(started,2000,input.info.mix->rate/2);
    auto last_device_check=started;
    uint64_t discontinuities=0;bool first_packet=true;
    while(!stop.stop_requested()){
        const auto now=GetTickCount64();
        if(volume_failed.load())return E_FAIL;
        const auto counters=bridge->playback_stats();
        if(now-last_device_check>=250){
            DWORD a=0,b=0;
            if(FAILED(input.device->GetState(&a))||FAILED(output.device->GetState(&b))||a!=DEVICE_STATE_ACTIVE||b!=DEVICE_STATE_ACTIVE)watchdog.fail(ljeq::StreamFault::device_lost);
            last_device_check=now;
        }
        dropped.store(counters.dropped_frames,std::memory_order_relaxed);
        missing.store(counters.missing_frames,std::memory_order_relaxed);
        if(watchdog.check(now,counters.missing_frames,counters.dropped_frames)!=ljeq::StreamFault::none)break;
        const HANDLE events[]={cancelled.get(),endpoints[event_order.first()],endpoints[event_order.second()]};
        const DWORD event=WaitForMultipleObjects(3,events,FALSE,100);
        if(event==WAIT_FAILED)return HRESULT_FROM_WIN32(GetLastError());
        if(event==WAIT_OBJECT_0||stop.stop_requested())break;
        if(event==WAIT_TIMEOUT)continue;
        if(event!=WAIT_OBJECT_0+1&&event!=WAIT_OBJECT_0+2)return E_FAIL;
        const auto endpoint=event_order.service(static_cast<unsigned>(event-WAIT_OBJECT_0-1));
        if(endpoint==0){
            for(unsigned packet=0;packet<8&&!stop.stop_requested();++packet){
                UINT32 available=0;hr=capture->GetNextPacketSize(&available);if(FAILED(hr))return hr;if(!available)break;
                BYTE* data=nullptr;UINT32 frames=0;DWORD flags=0;
                hr=capture->GetBuffer(&data,&frames,&flags,nullptr,nullptr);if(FAILED(hr))return hr;
                if(hr==AUDCLNT_S_BUFFER_EMPTY)break;
                const bool silent=(flags&AUDCLNT_BUFFERFLAGS_SILENT)!=0;
                if(!first_packet&&(flags&AUDCLNT_BUFFERFLAGS_DATA_DISCONTINUITY)){
                    ++discontinuities;gaps.store(discontinuities,std::memory_order_relaxed);
                    if(surround)surround->reset();
                    if(room)room->reset();
                }
                first_packet=false;
                bool accepted=false;
                if(frames<=LJEQ_MAX_BLOCK_FRAMES&&(silent||data)){
                    const auto bytes=silent?std::span<const std::uint8_t>{}:std::span<const std::uint8_t>(data,static_cast<std::size_t>(frames)*input.info.mix->frame_bytes);
                    accepted=bridge->push(bytes,frames,silent,spatial.read());
                }
                hr=capture->ReleaseBuffer(frames);if(FAILED(hr))return hr;
                if(!accepted){watchdog.fail(bridge->stats().dropped_frames?ljeq::StreamFault::overflow:ljeq::StreamFault::device_lost);break;}
                watchdog.captured(GetTickCount64(),frames);
            }
        }else{
            UINT32 padding=0;hr=output.client->GetCurrentPadding(&padding);if(FAILED(hr))return hr;
            if(padding>output.capacity)return E_FAIL;const UINT32 n=output.capacity-padding;if(!n)continue;
            BYTE* data=nullptr;hr=render->GetBuffer(n,&data);if(FAILED(hr))return hr;
            const auto status=data?bridge->pull(std::span<std::uint8_t>(data,static_cast<std::size_t>(n)*output.info.mix->frame_bytes),n,room.get(),spatial.read()):LJEQ_INVALID;
            hr=render->ReleaseBuffer(n,status<0?AUDCLNT_BUFFERFLAGS_SILENT:0);if(FAILED(hr))return hr;
            if(status<0)return E_FAIL;
            watchdog.rendered(GetTickCount64(),n);
        }
    }
    // Stop both streams before reporting; no callback runs after this function.
    const auto render_stop=output.stop(),capture_stop=input.stop();
    const auto stats=bridge->playback_stats();dropped.store(stats.dropped_frames);missing.store(stats.missing_frames);
    if(watchdog.status()!=ljeq::StreamFault::none)fault.store(static_cast<unsigned>(watchdog.status()));
    if(FAILED(render_stop))return render_stop;if(FAILED(capture_stop))return capture_stop;
    if(watchdog.status()!=ljeq::StreamFault::none)return E_FAIL;
    return S_OK;
}
    HRESULT run(std::stop_token stop,const std::wstring& in,const std::wstring& out,ljeq::WaveFormat input_mix,ljeq::WaveFormat output_mix,const std::wstring& master_id){
        Apartment apartment;if(FAILED(apartment.hr))return apartment.hr;
        ComPtr<IMMDeviceEnumerator> en;
        auto hr=CoCreateInstance(__uuidof(MMDeviceEnumerator),nullptr,CLSCTX_ALL,IID_PPV_ARGS(en.GetAddressOf()));if(FAILED(hr))return hr;
        Stream a,b;hr=inspect(en.Get(),in.c_str(),eCapture,a);if(SUCCEEDED(hr))hr=inspect(en.Get(),out.c_str(),eRender,b);
        if(FAILED(hr))return hr;
        if(!known_virtual(a.info.name)||known_virtual(b.info.name)||!ljeq::cable_compatible(a.info,b.info))return E_INVALIDARG;
        if(*a.info.mix!=input_mix||*b.info.mix!=output_mix)return AUDCLNT_E_UNSUPPORTED_FORMAT;
        if(stop.stop_requested())return S_OK;
        ComPtr<IMMDevice> master;
        if(!master_id.empty()){
            hr=en->GetDevice(master_id.c_str(),master.GetAddressOf());if(FAILED(hr))return hr;
        }
        return b.info.mix->channels==2?stream<2>(a,b,stop,master.Get()):stream<1>(a,b,stop,master.Get());
    }
public:
    LiveRoute()=default;LiveRoute(const LiveRoute&)=delete;LiveRoute& operator=(const LiveRoute&)=delete;
    ~LiveRoute(){stop();}
    State status() const noexcept{return state.load(std::memory_order_acquire);}
    bool active() const noexcept {auto s=status();return s==State::starting||s==State::playing;}
    void set_visuals_enabled(bool enabled){
        std::lock_guard lock(reading_mutex);
        visuals_enabled.store(enabled,std::memory_order_release);
        if(!enabled)latest={};
    }
    HRESULT last_error() const noexcept{return error.load();}
    // -1 means unavailable, -2 means mute, 0..100 is the Windows slider.
    int cable_level() const noexcept{return volume_percent.load(std::memory_order_relaxed);}
    unsigned fault_code() const noexcept{return fault.load();}
    uint64_t missing_frames() const noexcept{return missing.load();}
    uint64_t dropped_frames() const noexcept{return dropped.load();}
    uint64_t discontinuities() const noexcept{return gaps.load();}
    bool start(const ljeq::Endpoint& in,const ljeq::Endpoint& out,const ljeq::AdvancedProfile& profile,const std::wstring& master_id={}){
        if(active()||!ljeq::cable_compatible(in,out))return false;
        stop();{std::lock_guard lock(reading_mutex);latest={};}
        if(!playback.start(in.mix->rate,out.mix->channels,profile))return false;
        input_mask=in.mix->surround_mask;
        ++route_number;requested_room={};sync_room(profile);
        volume_percent.store(-1,std::memory_order_relaxed);
        dropped.store(0);missing.store(0);gaps.store(0);fault.store(0);error.store(S_OK);
        state.store(State::starting,std::memory_order_release);
        try{
            worker=std::jthread([this,in_id=in.id,out_id=out.id,input_mix=*in.mix,output_mix=*out.mix,master_id](std::stop_token token){
                HRESULT hr=E_FAIL;try{hr=run(token,in_id,out_id,input_mix,output_mix,master_id);}catch(...){hr=E_FAIL;}
                error.store(hr);state.store(SUCCEEDED(hr)?State::stopped:State::failed,std::memory_order_release);
            });
        }catch(...){playback.stop();state.store(State::failed);error.store(E_OUTOFMEMORY);return false;}
        return true;
    }
    void update(const ljeq::AdvancedProfile& profile){if(playback.update(profile))sync_room(profile);}
    bool discrete()const noexcept{return input_mask!=0;}
    bool side_pair()const noexcept{return input_mask==0x60f;}
    unsigned room_route()const noexcept{return route_number;}
    ljeq::RoomMix room_mix()const noexcept{return requested_room;}
    bool set_room(unsigned route,ljeq::RoomMix mix) noexcept {
        if(route!=route_number||!active()||!supports_split()||!mix.valid())return false;
        requested_room=mix;
        return spatial.publish(bypass_room?ljeq::RoomMix{}:mix);
    }
    bool supports_split() const noexcept{return playback.supports_split();}
    double attenuation_db() const noexcept{return playback.attenuation_db();}
    bool edit_rejected() const noexcept{return playback.edit_rejected();}
    uint64_t requested() const noexcept{return playback.requested();}
    uint64_t processed() const noexcept{return playback.processed();}
    ljeq::StudioSession::Reading read(){std::lock_guard lock(reading_mutex);if(status()!=State::playing)return {};auto r=latest;r.running=true;return r;}
    void stop(){if(worker.joinable()){worker.request_stop();worker.join();}playback.stop();state.store(State::idle,std::memory_order_release);}
};
}
