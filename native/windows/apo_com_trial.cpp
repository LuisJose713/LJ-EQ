// Native in-process COM audio engine. System-effect registration is not enabled.
// System-host initialization is separate from the local test class. No INF, registration or activation in audiodg.
#include "apo_adapter.hpp"
#include "apo_trial_id.hpp"
#include "apo_system_context.hpp"
#include "apo_property_store.hpp"
#include "apo_advanced_property.hpp"
#include "apo_trial_control.hpp"
#include <ljeq/stereo_wire.hpp>
#include <atomic>
#include <new>
#include <cstring>
#include <cwchar>
#include <mutex>
#if defined(_M_X64)
#include <xmmintrin.h>
#endif

namespace {
// Subnormal filter tails can cause severe CPU spikes on some x64 CPUs.
// Enable FTZ/DAZ only for this callback and restore the host's exact MXCSR
// on return. The threshold is far below any representable audible signal.
class ScopedRealtimeFloatMode {
#if defined(_M_X64)
    const unsigned previous=_mm_getcsr();
#endif
public:
    ScopedRealtimeFloatMode() noexcept {
#if defined(_M_X64)
        _mm_setcsr(previous|0x8040u);
#endif
    }
    ~ScopedRealtimeFloatMode() noexcept {
#if defined(_M_X64)
        _mm_setcsr(previous);
#endif
    }
    ScopedRealtimeFloatMode(const ScopedRealtimeFloatMode&)=delete;
    ScopedRealtimeFloatMode& operator=(const ScopedRealtimeFloatMode&)=delete;
};
std::atomic<unsigned long> objects{0},server_locks{0};
HRESULT result(int32_t rc) noexcept {
    return rc==LJEQ_OK?S_OK:rc==LJEQ_NO_MEMORY?E_OUTOFMEMORY:E_INVALIDARG;
}
bool format(IAudioMediaType* media,ljeq::WaveFormat& f) noexcept {
    if(!media)return false;
    const auto* w=media->GetAudioFormat();
    return w&&w->cbSize<=4096&&ljeq::parse_wave_format({reinterpret_cast<const std::uint8_t*>(w),18u+w->cbSize},f)&&f.type==ljeq::SampleType::ieee_float;
}
HRESULT negotiate(IAudioMediaType* opposite,IAudioMediaType* requested,IAudioMediaType** supported) noexcept {
    if(!supported)return E_POINTER;
    *supported=nullptr;
    if(!requested)return E_POINTER;
    ljeq::WaveFormat a{},b{};
    if(!format(requested,a)||(opposite&&(!format(opposite,b)||a.rate!=b.rate||a.channels!=b.channels)))return APOERR_FORMAT_NOT_SUPPORTED;
    requested->AddRef();*supported=requested;return S_OK;
}
class Trial final:public IAudioProcessingObject,public IAudioProcessingObjectRT,public IAudioProcessingObjectConfiguration,public ILjeqTrialControl,public ILjeqTrialAdvanced,public ILjeqTrialDynamic,public IAudioSystemEffects3,public IAudioProcessingObjectNotifications {
    std::atomic<ULONG> refs{1};
    ljeq::windows::ApoAdapter adapter;
    ljeq_settings_v1 settings{},second{};
    uint32_t domain=0;
    ljeq::wire::StereoSession control;
    bool initialized=false,locked=false;
    const bool system_host;
    ljeq::windows::SystemContext context;
    UINT32 channels=0;
    uint64_t startup_sequence=0;
    unsigned processing_rate=0;
    bool peak_guard=false;
    double guard_ceiling=-1.,guard_release=100.;
    std::array<ljeq_dynamic_band_v1,LJEQ_DYNAMIC_SLOTS> dynamic_bands{};
    // Only non-RT lifecycle and control callbacks take this mutex.
    std::mutex control_gate;
public:
    explicit Trial(bool system):system_host(system){++objects;}
    ~Trial(){--objects;}
    // The resident-lab callback reads the inline adapter and EffectHost from
    // this COM object as well as the separately locked DSP engine. Give this
    // object dedicated pages, never lock/unlock a shared CRT heap page.
    static Trial* create(bool system) noexcept {
#if defined(LJEQ_APO_VIRTUALLOCK_ENGINE)
        void* pages=VirtualAlloc(nullptr,sizeof(Trial),MEM_RESERVE|MEM_COMMIT,PAGE_READWRITE);
        if(!pages)return nullptr;
        if(!VirtualLock(pages,sizeof(Trial))){
            VirtualFree(pages,0,MEM_RELEASE);
            return nullptr;
        }
        try { return ::new(pages) Trial(system); }
        catch(...) {
            VirtualUnlock(pages,sizeof(Trial));
            VirtualFree(pages,0,MEM_RELEASE);
            return nullptr;
        }
#else
        try { return new(std::nothrow) Trial(system); }
        catch(...) { return nullptr; }
#endif
    }
    void destroy() noexcept {
#if defined(LJEQ_APO_VIRTUALLOCK_ENGINE)
        void* pages=this;
        this->~Trial();
        VirtualUnlock(pages,sizeof(Trial));
        VirtualFree(pages,0,MEM_RELEASE);
#else
        delete this;
#endif
    }
    HRESULT STDMETHODCALLTYPE QueryInterface(REFIID iid,void** out) override {
        if(!out)return E_POINTER;*out=nullptr;
        if(iid==__uuidof(IUnknown)||iid==__uuidof(IAudioProcessingObject))*out=static_cast<IAudioProcessingObject*>(this);
        else if(iid==__uuidof(IAudioProcessingObjectRT))*out=static_cast<IAudioProcessingObjectRT*>(this);
        else if(iid==__uuidof(IAudioProcessingObjectConfiguration))*out=static_cast<IAudioProcessingObjectConfiguration*>(this);
        else if(!system_host&&iid==__uuidof(ILjeqTrialControl))*out=static_cast<ILjeqTrialControl*>(this);
        else if(!system_host&&iid==__uuidof(ILjeqTrialAdvanced))*out=static_cast<ILjeqTrialAdvanced*>(this);
        else if(!system_host&&iid==__uuidof(ILjeqTrialDynamic))*out=static_cast<ILjeqTrialDynamic*>(this);
        else if(system_host&&iid==__uuidof(IAudioSystemEffects))*out=static_cast<IAudioSystemEffects*>(this);
        else if(system_host&&iid==__uuidof(IAudioSystemEffects2))*out=static_cast<IAudioSystemEffects2*>(this);
        else if(system_host&&iid==__uuidof(IAudioSystemEffects3))*out=static_cast<IAudioSystemEffects3*>(this);
        else if(system_host&&iid==__uuidof(IAudioProcessingObjectNotifications))*out=static_cast<IAudioProcessingObjectNotifications*>(this);
        else return E_NOINTERFACE;
        AddRef();return S_OK;
    }
    ULONG STDMETHODCALLTYPE AddRef() override {return ++refs;}
    ULONG STDMETHODCALLTYPE Release() override {auto n=--refs;if(!n)destroy();return n;}
    HRESULT STDMETHODCALLTYPE Initialize(UINT32 size,BYTE* data) override {
        std::lock_guard guard(control_gate);
        if(initialized)return APOERR_ALREADY_INITIALIZED;
        if(system_host){const auto hr=ljeq::windows::system_context(size,data,context);if(FAILED(hr))return hr;}
        else if(size||data)return E_INVALIDARG;
        const auto rc=ljeq_defaults(&settings,sizeof(settings));if(rc!=LJEQ_OK)return result(rc);
        second=settings;initialized=true;return S_OK;
    }
    HRESULT STDMETHODCALLTYPE SubmitProfile(UINT32 size,const BYTE* packet) override {
        std::lock_guard guard(control_gate);
        if(!initialized||!locked||system_host)return E_UNEXPECTED;
        if(!packet||!size||size>ljeq::wire::stereo_max_bytes)return E_INVALIDARG;
        const auto rc=control.accept({packet,size},[&](const ljeq::wire::StereoMessage& next){
            const auto status=next.domain?adapter.submit_split(next.domain,next.first,next.second,next.sequence):adapter.submit(next.first,next.sequence);
            if(status==LJEQ_OK){settings=next.first;second=next.second;domain=next.domain;}
            return status;
        });
        return rc==LJEQ_BUSY?HRESULT_FROM_WIN32(ERROR_BUSY):result(rc);
    }
    HRESULT STDMETHODCALLTYPE GetAcceptedSequence(UINT64* sequence) override {
        std::lock_guard guard(control_gate);
        if(!sequence)return E_POINTER;
        *sequence=control.accepted_sequence();return S_OK;
    }
    HRESULT STDMETHODCALLTYPE GetProcessedSequence(UINT64* sequence) override {
        std::lock_guard guard(control_gate);
        if(!sequence)return E_POINTER;
        if(!locked)return E_UNEXPECTED;
        return result(adapter.processed_revision(*sequence));
    }
    HRESULT STDMETHODCALLTYPE Reset() override {
        std::lock_guard guard(control_gate);
        // Non-RT and quiescent host contract; never call from APOProcess.
        if(!initialized)return E_UNEXPECTED;
        return locked?result(adapter.reset()):S_OK;
    }
    HRESULT STDMETHODCALLTYPE SetDynamicBand(UINT32 slot,const ljeq_dynamic_band_v1* band) override {
        std::lock_guard guard(control_gate);
        if(!initialized||system_host)return E_UNEXPECTED;
        if(!band||slot>=LJEQ_DYNAMIC_SLOTS)return E_INVALIDARG;
        ljeq::DynamicEq::PreparedBand validated{};
        if(!ljeq::DynamicEq::prepare(locked?processing_rate:44100,slot,*band,validated))return E_INVALIDARG;
        if(locked){
            const auto rc=adapter.submit_dynamic(slot,*band);
            if(rc!=LJEQ_OK)return rc==LJEQ_BUSY?HRESULT_FROM_WIN32(ERROR_BUSY):result(rc);
        }
        dynamic_bands[slot]=*band;return S_OK;
    }
    HRESULT STDMETHODCALLTYPE ConfigurePeakGuard(UINT32 enabled,double ceiling,double release) override {
        std::lock_guard guard(control_gate);
        if(!initialized||locked||system_host)return E_UNEXPECTED;
        if(enabled>1||!std::isfinite(ceiling)||ceiling< -12.||ceiling>0.||!std::isfinite(release)||release<10.||release>1000.)return E_INVALIDARG;
        peak_guard=enabled!=0;guard_ceiling=ceiling;guard_release=release;return S_OK;
    }
    HRESULT STDMETHODCALLTYPE GetLatency(HNSTIME* time) override {
        if(!time)return E_POINTER;*time=0;
        std::lock_guard guard(control_gate);
        if(!locked)return S_OK; // Before format lock no sample rate is established.
        uint32_t frames=0;
        const auto rc=adapter.latency_frames(frames);if(rc!=LJEQ_OK)return result(rc);
        *time=static_cast<HNSTIME>((uint64_t(frames)*10000000u+processing_rate-1)/processing_rate);
        return S_OK;
    }
    HRESULT STDMETHODCALLTYPE GetRegistrationProperties(APO_REG_PROPERTIES** out) override {
        if(!out)return E_POINTER;*out=nullptr;
        auto* p=static_cast<APO_REG_PROPERTIES*>(CoTaskMemAlloc(sizeof(APO_REG_PROPERTIES)));
        if(!p)return E_OUTOFMEMORY;std::memset(p,0,sizeof(*p));
        p->clsid=system_host?CLSID_LJEQ_System:CLSID_LJEQ_Trial;p->Flags=static_cast<APO_FLAG>(APO_FLAG_INPLACE|APO_FLAG_DEFAULT);
        constexpr wchar_t label[]=L"LJ-EQ Native Audio Engine";
        std::memcpy(p->szFriendlyName,label,sizeof(label));
        p->u32MajorVersion=0;p->u32MinorVersion=1;
        p->u32MinInputConnections=p->u32MaxInputConnections=p->u32MinOutputConnections=p->u32MaxOutputConnections=1;
        p->u32MaxInstances=1;p->u32NumAPOInterfaces=1;p->iidAPOInterfaceList[0]=__uuidof(IAudioProcessingObject);
        *out=p;return S_OK;
    }
    HRESULT STDMETHODCALLTYPE IsInputFormatSupported(IAudioMediaType* opposite,IAudioMediaType* requested,IAudioMediaType** supported) override {
        return negotiate(opposite,requested,supported);
    }
    HRESULT STDMETHODCALLTYPE IsOutputFormatSupported(IAudioMediaType* opposite,IAudioMediaType* requested,IAudioMediaType** supported) override {
        return negotiate(opposite,requested,supported);
    }
    HRESULT STDMETHODCALLTYPE GetInputChannelCount(UINT32* count) override {
        std::lock_guard guard(control_gate);
        if(!count)return E_POINTER;if(!locked)return E_UNEXPECTED;*count=channels;return S_OK;
    }
    HRESULT STDMETHODCALLTYPE LockForProcess(UINT32 ni,APO_CONNECTION_DESCRIPTOR** in,UINT32 no,APO_CONNECTION_DESCRIPTOR** out) override {
        std::lock_guard guard(control_gate);
        if(!initialized||locked||(system_host&&context.discovery_only))return E_UNEXPECTED;
        ljeq::HostConnection a{},b{};
        // Reject incompatible host descriptors before opening CAPX or changing
        // the stored startup profile. No device work for an invalid lock.
        if(ni!=1||no!=1||!in||!out||
           !ljeq::windows::ApoAdapter::describe(in[0],a)||
           !ljeq::windows::ApoAdapter::describe(out[0],b)||
           !ljeq::EffectHost::compatible(a,b))return E_INVALIDARG;

        ljeq::wire::NativeProfile startup{};
        if(system_host){
            // Re-read at every quiescent lock. An unavailable, unprovisioned,
            // malformed or format-incompatible store must not prevent normal
            // playback. Missing profiles intentionally start flat.
            ljeq_settings_v1 flat{};if(ljeq_defaults(&flat,sizeof(flat))!=LJEQ_OK)return E_FAIL;
            settings=second=flat;domain=0;startup_sequence=0;dynamic_bands={};
            if(context.capx){
                if(ljeq::windows::startup_endpoint_profile(context.endpoint.Get(),context.endpoint_id,a.format.rate,a.format.channels,startup)==S_OK){
                    auto render=startup;render.prepare_render();
                    settings=render.first;second=render.second;domain=render.domain;startup_sequence=startup.sequence;
                }
            }
        }
        // System host only: one bounded, non-RT retry with a neutral profile.
        // A failed optional profile must not leave partially configured DSP
        // state or advance its accepted revision. Never retry invalid host
        // descriptors (already rejected above), or change the local COM trial.
        const auto neutral_retry=[&]() -> HRESULT {
            adapter.unlock();
            ljeq_settings_v1 flat{};
            const auto rc=ljeq_defaults(&flat,sizeof(flat));
            if(rc!=LJEQ_OK)return result(rc);
            settings=second=flat;domain=0;startup_sequence=0;startup={};dynamic_bands={};
            return adapter.lock(ni,in,no,out,settings);
        };
        auto hr=domain?adapter.lock_split(ni,in,no,out,domain,settings,second):adapter.lock(ni,in,no,out,settings);
        if(FAILED(hr)&&system_host&&startup_sequence)hr=neutral_retry();
        if(FAILED(hr))return hr;
        // Latency and legacy advanced settings are latched at format lock.
        // New snapshots carry their own dynamic bank, never a delay change.
        ljeq::windows::AdvancedProfile advanced{};
        // A missing or corrupt static profile means a genuinely flat startup.
        // Do not activate stale advanced settings from an earlier profile.
        if(system_host&&context.capx&&startup_sequence){
            ljeq::windows::AdvancedProfile candidate{};
            if(ljeq::windows::startup_advanced(context.endpoint.Get(),context.endpoint_id,a.format.rate,candidate)==S_OK)advanced=candidate;
            // CAPX stores static and advanced settings separately. Recheck
            // the exact static snapshot after reading advanced settings;
            // a concurrent edit or endpoint loss must not start a mixed
            // configuration. This is best-effort, not an atomic snapshot.
            ljeq::wire::NativeProfile current{};
            ljeq::wire::NativeBytes expected{},actual{};
            std::array<char16_t,ljeq::wire::endpoint_limit> key{};
            if(context.endpoint_id.size()>key.size()){adapter.unlock();return E_INVALIDARG;}
            std::copy(context.endpoint_id.begin(),context.endpoint_id.end(),key.begin());
            const std::u16string_view id{key.data(),context.endpoint_id.size()};
            const auto n=ljeq::wire::encode_native(id,startup,expected);
            const auto status=ljeq::windows::startup_endpoint_profile(context.endpoint.Get(),context.endpoint_id,
                a.format.rate,a.format.channels,current);
            const auto size=status==S_OK?ljeq::wire::encode_native(id,current,actual):0;
            if(!n||size!=n||!std::equal(expected.begin(),expected.begin()+n,actual.begin())){
                advanced={};
                hr=neutral_retry();
                if(FAILED(hr))return hr;
            }
        }
        // Keep the original bytes for the ownership recheck above.
        startup.prepare_render();
        int32_t advanced_status=LJEQ_OK;
        if(system_host?advanced.peak_guard:peak_guard)
            advanced_status=adapter.configure_peak_guard(system_host?advanced.ceiling:guard_ceiling,system_host?advanced.release:guard_release);
        if(system_host)dynamic_bands=advanced.bands;
        const auto& configured_bands=startup.dynamic?*startup.dynamic:dynamic_bands;
        for(unsigned i=0;advanced_status==LJEQ_OK&&i<configured_bands.size();++i)if(configured_bands[i].struct_size)
            advanced_status=adapter.configure_dynamic(i,configured_bands[i]);
        if(advanced_status!=LJEQ_OK){
            if(!system_host){adapter.unlock();return result(advanced_status);}
            // Discard all partially applied advanced effects, including
            // latency-changing protection, before reporting a successful lock.
            hr=neutral_retry();
            if(FAILED(hr))return hr;
        }
        if(system_host){
            const auto rc=adapter.bind_native(startup_sequence,startup.room);
            if(rc!=LJEQ_OK){adapter.unlock();return result(rc);}
        }else if(const auto sequence=control.accepted_sequence()){
            const auto tagged=domain?adapter.submit_split(domain,settings,second,sequence):adapter.submit(settings,sequence);
            if(tagged!=LJEQ_OK){adapter.unlock();return result(tagged);}
        }
        locked=true;channels=a.format.channels;processing_rate=a.format.rate;return S_OK;
    }
    HRESULT STDMETHODCALLTYPE UnlockForProcess() override {
        std::lock_guard guard(control_gate);
        if(!locked)return E_UNEXPECTED;adapter.unlock();locked=false;channels=0;processing_rate=0;return S_OK;
    }
    // The effect is a fixed EQ processing stage once initialized. Its
    // per-profile bypass remains controlled through CAPX, not the OS state
    // setter. No mutable discovery list or event subscription is advertised.
    HRESULT STDMETHODCALLTYPE GetEffectsList(LPGUID* out,UINT* count,HANDLE) override {
        if(!out||!count)return E_POINTER;
        *out=nullptr;*count=0;
        std::lock_guard guard(control_gate);
        if(!system_host||!initialized)return E_UNEXPECTED;
        auto* effect=static_cast<GUID*>(CoTaskMemAlloc(sizeof(GUID)));
        if(!effect)return E_OUTOFMEMORY;
        *effect=LJEQ_EQUALIZER_EFFECT;
        *out=effect;*count=1;return S_OK;
    }
    HRESULT STDMETHODCALLTYPE GetControllableSystemEffectsList(AUDIO_SYSTEMEFFECT** out,UINT* count,HANDLE) override {
        if(!out||!count)return E_POINTER;
        *out=nullptr;*count=0;
        std::lock_guard guard(control_gate);
        if(!system_host||!initialized)return E_UNEXPECTED;
        auto* effect=static_cast<AUDIO_SYSTEMEFFECT*>(CoTaskMemAlloc(sizeof(AUDIO_SYSTEMEFFECT)));
        if(!effect)return E_OUTOFMEMORY;
        *effect={LJEQ_EQUALIZER_EFFECT,FALSE,AUDIO_SYSTEMEFFECT_STATE_ON};
        *out=effect;*count=1;return S_OK;
    }
    HRESULT STDMETHODCALLTYPE SetAudioSystemEffectState(GUID effect,AUDIO_SYSTEMEFFECT_STATE) override {
        // Explicitly non-controllable: do not claim a state change we did not
        // apply to the DSP. Settings/profile bypass is a separate mechanism.
        return effect==LJEQ_EQUALIZER_EFFECT?E_NOTIMPL:HRESULT_FROM_WIN32(ERROR_NOT_FOUND);
    }
    HRESULT STDMETHODCALLTYPE GetApoNotificationRegistrationInfo(APO_NOTIFICATION_DESCRIPTOR** out,DWORD* count) override {
        if(!out||!count)return E_POINTER;
        *out=nullptr;*count=0;
        std::lock_guard guard(control_gate);
        if(!system_host||!initialized||!context.capx||context.discovery_only||!context.endpoint)return S_OK;
        auto* d=static_cast<APO_NOTIFICATION_DESCRIPTOR*>(CoTaskMemAlloc(sizeof(APO_NOTIFICATION_DESCRIPTOR)));
        if(!d)return E_OUTOFMEMORY;
        std::memset(d,0,sizeof(*d));
        d->type=APO_NOTIFICATION_TYPE_SYSTEM_EFFECTS_PROPERTY_CHANGE;
        d->audioSystemEffectsPropertyChange.device=context.endpoint.Get();
        d->audioSystemEffectsPropertyChange.device->AddRef();
        d->audioSystemEffectsPropertyChange.propertyStoreContext=ljeq::windows::profile_context;
        *out=d;*count=1;return S_OK;
    }
    void STDMETHODCALLTYPE HandleNotification(APO_NOTIFICATION* notification) override {
        const bool preview=ljeq::windows::preview_notification(notification);
        if(!preview&&!ljeq::windows::profile_notification(notification))return;
        std::lock_guard guard(control_gate);
        if(!system_host||!locked||!context.capx||context.discovery_only)return;
        const auto& p=notification->audioSystemEffectsPropertyChange;
        LPWSTR raw=nullptr;
        const auto hr=p.endpoint->GetId(&raw);
        struct FreeId{LPWSTR p;~FreeId(){CoTaskMemFree(p);}} free_id{raw};
        // A partial COM result or stale/inactive device must not admit a
        // live update. Match the same canonical ID used by the CAPX packet.
        if(hr!=S_OK||!raw||context.endpoint_id!=raw)return;
        DWORD state=0;
        if(p.endpoint->GetState(&state)!=S_OK||state!=DEVICE_STATE_ACTIVE)return;
        Microsoft::WRL::ComPtr<IMMEndpoint> direction;
        if(p.endpoint->QueryInterface(IID_PPV_ARGS(direction.GetAddressOf()))!=S_OK||!direction)return;
        EDataFlow flow=eAll;
        if(direction->GetDataFlow(&flow)!=S_OK||flow!=eRender)return;
        const auto size=context.endpoint_id.size();
        if(!size||size>ljeq::wire::endpoint_limit)return;
        std::array<char16_t,ljeq::wire::endpoint_limit> id{};
        for(std::size_t i=0;i<size;++i)id[i]=static_cast<char16_t>(context.endpoint_id[i]);
        if(preview){
            ljeq::wire::PreviewRequest temp{};
            if(ljeq::windows::read_preview_property(p.propertyStore,{id.data(),size},temp)!=S_OK||
               temp.sequence!=startup_sequence||temp.rate!=processing_rate||temp.channels!=channels)return;
            switch(temp.action){
                case ljeq::wire::PreviewAction::solo:(void)adapter.solo_native(temp.slot,temp.sequence);break;
                case ljeq::wire::PreviewAction::delta:(void)adapter.monitor_native(temp.sequence,true,temp.slot);break;
                case ljeq::wire::PreviewAction::match:(void)adapter.monitor_native(temp.sequence,false,temp.slot);break;
                case ljeq::wire::PreviewAction::tone:(void)adapter.preview_native(&temp.curve,temp.sequence);break;
                case ljeq::wire::PreviewAction::cancel:(void)adapter.preview_native(nullptr,temp.sequence);break;
            }
            return;
        }
        (void)ljeq::windows::refresh_profile(p.propertyStore,{id.data(),size},processing_rate,channels,startup_sequence,[&](ljeq::wire::NativeProfile candidate){
            candidate.prepare_render();
            const auto& bands=candidate.dynamic?*candidate.dynamic:dynamic_bands;
            const auto rc=adapter.submit_native(candidate.domain,candidate.first,candidate.second,bands,candidate.sequence,candidate.room);
            if(rc==LJEQ_OK){settings=candidate.first;second=candidate.second;domain=candidate.domain;}
            return rc;
        });
    }
    void STDMETHODCALLTYPE APOProcess(UINT32 ni,APO_CONNECTION_PROPERTY** in,UINT32 no,APO_CONNECTION_PROPERTY** out) override {
        // Adapter returns invalid/zero output for an unlocked host with recognized connection properties.
        const ScopedRealtimeFloatMode float_mode;
        adapter.process(ni,in,no,out);
    }
    UINT32 STDMETHODCALLTYPE CalcInputFrames(UINT32 output) override {return output;}
    UINT32 STDMETHODCALLTYPE CalcOutputFrames(UINT32 input) override {return input;}
};
class Factory final:public IClassFactory {
    std::atomic<ULONG> refs{1};
public:
    const bool system_host;
    explicit Factory(bool system):system_host(system){++objects;}
    ~Factory(){--objects;}
    HRESULT STDMETHODCALLTYPE QueryInterface(REFIID iid,void** out) override {
        if(!out)return E_POINTER;*out=nullptr;
        if(iid!=__uuidof(IUnknown)&&iid!=__uuidof(IClassFactory))return E_NOINTERFACE;
        *out=static_cast<IClassFactory*>(this);AddRef();return S_OK;
    }
    ULONG STDMETHODCALLTYPE AddRef() override {return ++refs;}
    ULONG STDMETHODCALLTYPE Release() override {auto n=--refs;if(!n)delete this;return n;}
    HRESULT STDMETHODCALLTYPE CreateInstance(IUnknown* outer,REFIID iid,void** out) override {
        if(!out)return E_POINTER;*out=nullptr;if(outer)return CLASS_E_NOAGGREGATION;
        auto* obj=Trial::create(system_host);if(!obj)return E_OUTOFMEMORY;
        const auto hr=obj->QueryInterface(iid,out);obj->Release();return hr;
    }
    HRESULT STDMETHODCALLTYPE LockServer(BOOL lock) override {
        if(lock){++server_locks;return S_OK;}
        auto n=server_locks.load();while(n&&!server_locks.compare_exchange_weak(n,n-1)){}
        return n?S_OK:E_UNEXPECTED;
    }
};
}
STDAPI DllGetClassObject(REFCLSID clsid,REFIID iid,void** out){
    if(!out)return E_POINTER;*out=nullptr;if(clsid!=CLSID_LJEQ_Trial&&clsid!=CLSID_LJEQ_System)return CLASS_E_CLASSNOTAVAILABLE;
    auto* factory=new(std::nothrow) Factory(clsid==CLSID_LJEQ_System);if(!factory)return E_OUTOFMEMORY;
    const auto hr=factory->QueryInterface(iid,out);factory->Release();return hr;
}
STDAPI DllCanUnloadNow(){
    return objects.load()==0&&server_locks.load()==0?S_OK:S_FALSE;
}
