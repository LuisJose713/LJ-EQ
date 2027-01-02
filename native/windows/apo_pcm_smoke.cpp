#include <memory>
// SDK test with synthetic PCM, explicit DLL loading and a minimal test media type.
// No registry, real devices or service activation.
#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>
#include <audioenginebaseapo.h>
#include <audiomediatype.h>
#include <wrl/client.h>
#include "apo_trial_id.hpp"
#include "../tests/apo_response_fixture.hpp"
#include "apo_trial_control.hpp"
#include "apo_property_store.hpp"
#include "apo_advanced_property.hpp"
#include "apo_edit_queue.hpp"
#include "apo_control_worker.hpp"
#include "studio_native_route.hpp"
#include <string>
#include <string_view>
#include <algorithm>
#include <ljeq/stereo_wire.hpp>
#include <ljeq/oversampled_peak.hpp>
#include <cmath>
#include <numbers>
#include <array>
#include <atomic>
#include <functional>
#include <iostream>
#include <stdexcept>
#include <new>
#if defined(_M_X64)
#include <xmmintrin.h>
#endif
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
constexpr wchar_t primary_id[]=L"{0.0.0.00000000}.{11223344-5566-7788-99AA-BBCCDDEEFF00}";
constexpr wchar_t foreign_id[]=L"{0.0.0.00000000}.{11223344-5566-7788-99AA-BBCCDDEEFF01}";
constexpr std::u16string_view primary_wire=u"{0.0.0.00000000}.{11223344-5566-7788-99AA-BBCCDDEEFF00}";
// Simulate the official CAPX activation boundary. The host fixture never
// accesses a real driver; writes are opt-in for the in-memory fixture only.
class UserStore final:public IAudioSystemEffectsPropertyStore {
    std::atomic<ULONG> refs{1};
    ComPtr<IPropertyStore> store;
public:
    bool writable=false;
    HRESULT open_result=S_OK;
    unsigned reads_until_change=0;
    std::function<void()> on_read,on_write;
    ljeq::wire::NativeProfile replacement{};
    explicit UserStore(IPropertyStore* p):store(p){}
    HRESULT STDMETHODCALLTYPE QueryInterface(REFIID iid,void** out) override {
        if(!out)return E_POINTER;*out=nullptr;
        if(iid!=__uuidof(IUnknown)&&iid!=__uuidof(IAudioSystemEffectsPropertyStore))return E_NOINTERFACE;
        *out=static_cast<IAudioSystemEffectsPropertyStore*>(this);AddRef();return S_OK;
    }
    ULONG STDMETHODCALLTYPE AddRef() override{return ++refs;}
    ULONG STDMETHODCALLTYPE Release() override{auto n=--refs;if(!n)delete this;return n;}
    HRESULT STDMETHODCALLTYPE OpenDefaultPropertyStore(DWORD,IPropertyStore** out) override {
        if(!out)return E_POINTER;*out=nullptr;return E_ACCESSDENIED;
    }
    HRESULT STDMETHODCALLTYPE OpenUserPropertyStore(DWORD access,IPropertyStore** out) override {
        if(!out)return E_POINTER;*out=nullptr;
        if(access!=STGM_READ&&!(writable&&access==STGM_READWRITE))return E_ACCESSDENIED;
        if(access==STGM_READ&&on_read)on_read();
        if(access==STGM_READWRITE&&on_write)on_write();
        if(open_result!=S_OK){
            // Simulate a partial success with a returned interface: the
            // client must release it and never report a valid store.
            if(SUCCEEDED(open_result)&&store)store.CopyTo(out);
            return open_result;
        }
        if(access==STGM_READ&&reads_until_change&&!--reads_until_change){
            const auto hr=ljeq::windows::write_profile_property(store.Get(),primary_wire,replacement);
            if(hr!=S_OK)return hr;
        }
        return store?store.CopyTo(out):HRESULT_FROM_WIN32(ERROR_NOT_FOUND);
    }
    HRESULT STDMETHODCALLTYPE OpenVolatilePropertyStore(DWORD,IPropertyStore** out) override {
        if(!out)return E_POINTER;*out=nullptr;return E_ACCESSDENIED;
    }
    HRESULT STDMETHODCALLTYPE RegisterPropertyChangeNotification(IAudioSystemEffectsPropertyChangeNotificationClient*) override{return E_NOTIMPL;}
    HRESULT STDMETHODCALLTYPE UnregisterPropertyChangeNotification(IAudioSystemEffectsPropertyChangeNotificationClient*) override{return E_NOTIMPL;}
    HRESULT STDMETHODCALLTYPE ResetUserPropertyStore() override{return E_ACCESSDENIED;}
    HRESULT STDMETHODCALLTYPE ResetVolatilePropertyStore() override{return E_ACCESSDENIED;}
};
class Endpoint final:public IMMDevice,public IMMEndpoint {
    std::atomic<ULONG> refs{1};
    const wchar_t* id;
    EDataFlow direction;
    ComPtr<IAudioSystemEffectsPropertyStore> capx_store;
    DWORD state=DEVICE_STATE_ACTIVE;
    HRESULT id_result=S_OK,state_result=S_OK,flow_result=S_OK;
public:
    void set_id_result(HRESULT result){id_result=result;}
    void set_state_result(HRESULT result){state_result=result;}
    void set_flow_result(HRESULT result){flow_result=result;}
    void provision(IAudioSystemEffectsPropertyStore* store){capx_store=store;}
    void set_state(DWORD next){state=next;}
    Endpoint(const wchar_t* id,EDataFlow flow=eRender):id(id),direction(flow){}
    HRESULT STDMETHODCALLTYPE QueryInterface(REFIID iid,void** out) override {
        if(!out)return E_POINTER;*out=nullptr;
        if(iid==__uuidof(IUnknown)||iid==__uuidof(IMMDevice))*out=static_cast<IMMDevice*>(this);
        else if(iid==__uuidof(IMMEndpoint))*out=static_cast<IMMEndpoint*>(this);
        else return E_NOINTERFACE;
        AddRef();return S_OK;
    }
    ULONG STDMETHODCALLTYPE AddRef() override{return ++refs;}
    ULONG STDMETHODCALLTYPE Release() override{auto n=--refs;if(!n)delete this;return n;}
    HRESULT STDMETHODCALLTYPE Activate(REFIID iid,DWORD cls,PROPVARIANT* param,void** out) override {
        if(!out)return E_POINTER;*out=nullptr;
        if(iid!=__uuidof(IAudioSystemEffectsPropertyStore)||cls!=CLSCTX_INPROC_SERVER||
           !param||param->vt!=VT_CLSID||!param->puuid||
           *param->puuid!=ljeq::windows::profile_context)return E_INVALIDARG;
        return capx_store?capx_store->QueryInterface(iid,out):E_ACCESSDENIED;
    }
    HRESULT STDMETHODCALLTYPE OpenPropertyStore(DWORD,IPropertyStore** out) override {
        if(!out)return E_POINTER;*out=nullptr;return E_ACCESSDENIED;
    }
    HRESULT STDMETHODCALLTYPE GetId(LPWSTR* out) override {
        if(!out)return E_POINTER;*out=nullptr;
        const auto size=(std::wcslen(id)+1)*sizeof(wchar_t);
        auto* copy=static_cast<wchar_t*>(CoTaskMemAlloc(size));if(!copy)return E_OUTOFMEMORY;
        std::memcpy(copy,id,size);*out=copy;return id_result;
    }
    HRESULT STDMETHODCALLTYPE GetState(DWORD* out) override{if(!out)return E_POINTER;*out=state;return state_result;}
    HRESULT STDMETHODCALLTYPE GetDataFlow(EDataFlow* flow) override{if(!flow)return E_POINTER;*flow=direction;return flow_result;}
};
class Collection final:public IMMDeviceCollection {
    std::atomic<ULONG> refs{1};
    ComPtr<IMMDevice> device;
public:
    HRESULT count_result=S_OK,item_result=S_OK;
    explicit Collection(IMMDevice* d):device(d){}
    HRESULT STDMETHODCALLTYPE QueryInterface(REFIID iid,void** out) override {
        if(!out)return E_POINTER;*out=nullptr;
        if(iid!=__uuidof(IUnknown)&&iid!=__uuidof(IMMDeviceCollection))return E_NOINTERFACE;
        *out=static_cast<IMMDeviceCollection*>(this);AddRef();return S_OK;
    }
    ULONG STDMETHODCALLTYPE AddRef() override{return ++refs;}
    ULONG STDMETHODCALLTYPE Release() override{auto n=--refs;if(!n)delete this;return n;}
    HRESULT STDMETHODCALLTYPE GetCount(UINT* out) override{if(!out)return E_POINTER;*out=device?1:0;return count_result;}
    HRESULT STDMETHODCALLTYPE Item(UINT i,IMMDevice** out) override{
        if(!out)return E_POINTER;*out=nullptr;if(i||!device)return E_INVALIDARG;
        const auto hr=device.CopyTo(out);
        return hr==S_OK?item_result:hr;
    }
};
// Worker owns its synthetic endpoint and memory store in its own COM apartment.
// No actual device resolution or writes to system configuration.
bool worker_test(){
    using namespace ljeq::windows;
    ApoControlWorker worker(primary_id);
    auto resolver=[cached=ComPtr<IMMDevice>{}](ComPtr<IMMDevice>& device) mutable ->HRESULT{
        if(cached){device=cached;return S_OK;}
        ComPtr<IPropertyStore> store;
        auto hr=PSCreateMemoryPropertyStore(IID_PPV_ARGS(store.GetAddressOf()));
        if(FAILED(hr))return hr;
        auto* endpoint=new(std::nothrow) Endpoint(primary_id);
        if(!endpoint)return E_OUTOFMEMORY;
        device.Attach(endpoint);
        auto* user=new(std::nothrow) UserStore(store.Get());
        if(!user)return E_OUTOFMEMORY;
        user->writable=true;endpoint->provision(user);user->Release();
        cached=device;return S_OK;
    };
    if(!worker.start(resolver))return false;
    ljeq_settings_v1 first{},second{};
    if(ljeq_defaults(&first,sizeof(first))!=LJEQ_OK)return false;
    second=first;
    AdvancedProfile advanced{};
    if(worker.submit_advanced(48000,2,advanced))return false;
    for(unsigned i=0;i<500;++i){first.preamp_db=-double(i%24);if(!worker.submit(48000,2,0,first,second))return false;}
    auto bad=first;bad.preamp_db=3;
    if(worker.submit(48000,2,0,bad,second))return false;
    const auto deadline=GetTickCount64()+5000;
    auto state=worker.snapshot();
    while(state.stored!=500&&state.running&&GetTickCount64()<deadline){
        std::this_thread::sleep_for(std::chrono::milliseconds(10));state=worker.snapshot();
    }
    if(!state.running||state.stored!=500||state.status!=S_OK||!state.confirmed_writes||
       state.confirmed_writes+state.superseded_edits!=500||
       state.last_submit_to_store_us>state.max_submit_to_store_us||
       state.last_commit_us>state.last_submit_to_store_us)return false;
    // The mock denies volatile access. No fallback into the user store
    // and no disruption of subsequent profile writes.
    if(worker.preview(state.revision+1,48000,2,&first)||!worker.preview(state.revision,48000,2,&first))return false;
    const auto preview_deadline=GetTickCount64()+5000;
    auto audition=worker.snapshot();
    while(audition.running&&audition.preview_status==E_PENDING&&GetTickCount64()<preview_deadline){
        std::this_thread::sleep_for(std::chrono::milliseconds(10));audition=worker.snapshot();
    }
    if(!audition.running||audition.preview_status!=E_ACCESSDENIED||audition.revision!=state.revision||
       audition.confirmed_writes!=state.confirmed_writes)return false;
    advanced.peak_guard=true;
    advanced.bands[0]={sizeof(ljeq_dynamic_band_v1),1,1000.,1.,-40.,-9.,5.,100.};
    auto invalid=advanced;invalid.ceiling=1;
    if(worker.submit_advanced(48000,2,invalid))return false;
    for(uint64_t ticket=1;ticket<=2;++ticket){
        if(!worker.submit_advanced(48000,2,advanced))return false;
        const auto until=GetTickCount64()+5000;
        auto applied=worker.snapshot();
        while(applied.running&&applied.advanced_stored!=ticket&&GetTickCount64()<until){
            std::this_thread::sleep_for(std::chrono::milliseconds(10));applied=worker.snapshot();
        }
        if(!applied.running||applied.advanced_requested!=ticket||applied.advanced_stored!=ticket||
           applied.advanced_status!=(ticket==1?S_OK:S_FALSE)||applied.stored!=500)return false;
    }
    worker.request_stop();worker.join();
    const auto final=worker.snapshot();
    if(worker.submit(48000,2,0,first,second))return false;
    if(final.running||final.requested!=500||final.stored!=500||!final.revision||final.revision>500||final.status!=S_OK)return false;
    // Deterministically hold the resolver while a newer band edit arrives.
    // The first committed revision must be the latest complete edit, not
    // an obsolete one followed by a second write. Bound every wait, even
    // when the fixture fails, so destruction cannot hang the CI runner.
    {
        ApoControlWorker coalesced(primary_id);
        auto entered=std::make_shared<std::atomic<bool>>(false);
        auto release=std::make_shared<std::atomic<bool>>(false);
        if(!coalesced.start([resolver,entered,release](ComPtr<IMMDevice>& out) mutable ->HRESULT{
            entered->store(true);
            const auto until=GetTickCount64()+5000;
            while(!release->load()&&GetTickCount64()<until)std::this_thread::sleep_for(std::chrono::milliseconds(1));
            if(!release->load())return HRESULT_FROM_WIN32(ERROR_TIMEOUT);
            return resolver(out);
        }))return false;
        auto old_edit=first;old_edit.bands[3].gain_db=-3;
        if(!coalesced.submit(48000,2,0,old_edit,second)){release->store(true);return false;}
        const auto until=GetTickCount64()+5000;
        while(!entered->load()&&GetTickCount64()<until)std::this_thread::sleep_for(std::chrono::milliseconds(1));
        auto new_edit=old_edit;new_edit.bands[3].gain_db=-9;
        const bool admitted=entered->load()&&coalesced.submit(48000,2,0,new_edit,second);
        release->store(true);
        if(!admitted)return false;
        auto current=coalesced.snapshot();
        const auto done=GetTickCount64()+5000;
        while(current.running&&current.stored!=2&&GetTickCount64()<done){
            std::this_thread::sleep_for(std::chrono::milliseconds(1));current=coalesced.snapshot();
        }
        coalesced.request_stop();coalesced.join();
        if(!current.running||current.requested!=2||current.stored!=2||current.revision!=1||current.status!=S_OK||
           current.confirmed_writes!=1||current.superseded_edits!=1||
           current.last_submit_to_store_us!=current.max_submit_to_store_us||
           current.last_commit_us>current.last_submit_to_store_us)return false;
    }
    // A failed resolver or different endpoint permanently ends this generation.
    // No system device, no actual write. The next submit must be rejected.
    auto fail_closed=[&](ApoControlWorker::Resolver resolve,HRESULT expected){
        ApoControlWorker guarded(primary_id);
        if(!guarded.start(std::move(resolve))||!guarded.submit(48000,2,0,first,second))return false;
        const auto until=GetTickCount64()+5000;
        auto st=guarded.snapshot();
        while(st.running&&GetTickCount64()<until){std::this_thread::sleep_for(std::chrono::milliseconds(10));st=guarded.snapshot();}
        guarded.request_stop();guarded.join();
        if(st.running||st.status!=expected||st.stored!=0||st.revision!=0||
           guarded.submit(48000,2,0,first,second))return false;
        // Recovery must require a new explicit lifecycle, not a stale edit.
        // Restart the same worker with a fresh synthetic authorized resolver.
        if(!guarded.start(resolver))return false;
        const auto fresh=guarded.snapshot();
        if(!fresh.running||fresh.requested||fresh.stored||fresh.revision||fresh.status!=E_PENDING||
           fresh.confirmed_writes||fresh.superseded_edits||fresh.max_submit_to_store_us)return false;
        if(!guarded.submit(48000,2,0,first,second))return false;
        const auto recovery_deadline=GetTickCount64()+5000;
        auto recovered=guarded.snapshot();
        while(recovered.running&&recovered.stored!=1&&GetTickCount64()<recovery_deadline){
            std::this_thread::sleep_for(std::chrono::milliseconds(10));recovered=guarded.snapshot();
        }
        guarded.request_stop();guarded.join();
        const auto recovered_final=guarded.snapshot();
        return !recovered_final.running&&recovered_final.requested==1&&recovered_final.stored==1&&
            recovered_final.revision==1&&recovered_final.status==S_OK;
    };
    // Loss of authorization after a successful publication must preserve
    // the last confirmed revision and reject every subsequent edit.
    {
        ApoControlWorker interrupted(primary_id);
        auto attempts=std::make_shared<std::atomic<unsigned>>(0);
        if(!interrupted.start([resolver,attempts](ComPtr<IMMDevice>& out) mutable ->HRESULT{
            if(attempts->fetch_add(1)!=0)return HRESULT_FROM_WIN32(ERROR_DEVICE_NOT_CONNECTED);
            return resolver(out);
        })||!interrupted.submit(48000,2,0,first,second))return false;
        auto until=GetTickCount64()+5000;
        auto before=interrupted.snapshot();
        while(before.running&&before.stored!=1&&GetTickCount64()<until){
            std::this_thread::sleep_for(std::chrono::milliseconds(10));before=interrupted.snapshot();
        }
        if(!before.running||before.stored!=1||before.status!=S_OK||!before.revision)return false;
        auto changed=first;changed.preamp_db=-12;
        if(!interrupted.submit(48000,2,0,changed,second))return false;
        until=GetTickCount64()+5000;
        auto after=interrupted.snapshot();
        while(after.running&&GetTickCount64()<until){
            std::this_thread::sleep_for(std::chrono::milliseconds(10));after=interrupted.snapshot();
        }
        interrupted.request_stop();interrupted.join();
        if(after.running||after.requested!=2||after.stored!=1||after.revision!=before.revision||
           after.status!=HRESULT_FROM_WIN32(ERROR_DEVICE_NOT_CONNECTED)||
           interrupted.submit(48000,2,0,first,second))return false;
    }
    // Studio's adapter must not start on inventory alone. All evidence here
    // is deliberately synthetic; the resolver owns only a memory store.
    ljeq::deployment::Inventory inventory{};
    inventory.native=true;inventory.native_count=1;inventory.effects=1;
    ljeq::deployment::HandoffEvidence evidence{};
    StudioNativeRoute studio(primary_id,48000,2);
    if(studio.start(inventory,evidence,true,resolver))return false;
    evidence={true,true,true,true,true,true,true};
    if(studio.start(inventory,evidence,false,resolver))return false;
    inventory.external_eq_count=1;
    if(studio.start(inventory,evidence,true,resolver))return false;
    inventory.external_eq_count=0;
    if(!studio.start(inventory,evidence,true,resolver))return false;
    ljeq::AdvancedProfile edit{};
    edit.domain=LJEQ_EQ_LR;edit.first=first;edit.second=second;
    edit.first.preamp_db=-6;edit.second.preamp_db=-3;
    edit.dynamic[15]=advanced.bands[0];
    auto invalid_edit=edit;invalid_edit.dynamic[15].q=0;
    if(studio.submit(primary_id,48000,2,invalid_edit)||studio.snapshot().requested)return false;
    if(!studio.submit(primary_id,48000,2,edit))return false;
    auto wait_for=[&](bool advanced_write){
        const auto until=GetTickCount64()+5000;
        auto status=studio.snapshot();
        while(status.running&&(advanced_write?status.advanced_stored:status.stored)!=1&&GetTickCount64()<until){
            std::this_thread::sleep_for(std::chrono::milliseconds(10));status=studio.snapshot();
        }
        return status.running&&(advanced_write?status.advanced_stored:status.stored)==1;
    };
    if(!wait_for(false)||!studio.submit_advanced(primary_id,48000,2,advanced)||!wait_for(true))return false;
    // A rate change ends the generation, even with the same endpoint ID.
    if(studio.observe(primary_id,96000,2)||studio.submit(primary_id,48000,2,edit))return false;
    studio.join();
    if(studio.snapshot().running)return false;
    return fail_closed([](ComPtr<IMMDevice>&)->HRESULT{return E_ACCESSDENIED;},E_ACCESSDENIED)&&
        fail_closed([](ComPtr<IMMDevice>&)->HRESULT{return S_OK;},E_UNEXPECTED)&&
        fail_closed([](ComPtr<IMMDevice>&)->HRESULT{return S_FALSE;},E_UNEXPECTED)&&
        // A partially successful resolver returning a real pointer must
        // never permit CAPX publication, even if the device itself is valid.
        fail_closed([resolver](ComPtr<IMMDevice>& out) mutable ->HRESULT{
            const auto hr=resolver(out);return hr==S_OK?S_FALSE:hr;
        },E_UNEXPECTED)&&
        // Transient STORE failures may retry; a failed route resolution
        // must instead invalidate the entire authorization generation.
        fail_closed([](ComPtr<IMMDevice>&)->HRESULT{return HRESULT_FROM_WIN32(ERROR_BUSY);},
            HRESULT_FROM_WIN32(ERROR_BUSY))&&
        fail_closed([](ComPtr<IMMDevice>&)->HRESULT{throw std::runtime_error("synthetic resolver failure");},E_FAIL)&&
        fail_closed([](ComPtr<IMMDevice>& out)->HRESULT{
            out.Attach(new(std::nothrow) Endpoint(foreign_id));return out?S_OK:E_OUTOFMEMORY;
        },E_INVALIDARG);
}
bool system_test(GetFactory get){
    using namespace ljeq::windows;
    ComPtr<IMMDevice> device,foreign,capture;
    auto* primary=new(std::nothrow) Endpoint(primary_id);
    device.Attach(primary);
    foreign.Attach(new(std::nothrow) Endpoint(foreign_id));
    capture.Attach(new(std::nothrow) Endpoint(primary_id,eCapture));
    if(!device||!foreign||!capture)return false;
    ComPtr<IMMDeviceCollection> collection,wrong;
    collection.Attach(new(std::nothrow) Collection(device.Get()));
    wrong.Attach(new(std::nothrow) Collection(capture.Get()));
    if(!collection||!wrong)return false;
    ComPtr<IClassFactory> f;ComPtr<IAudioProcessingObject> apo;
    if(FAILED(get(CLSID_LJEQ_System,IID_PPV_ARGS(f.GetAddressOf())))||
       FAILED(f->CreateInstance(nullptr,IID_PPV_ARGS(apo.GetAddressOf()))))return false;
    ComPtr<IAudioSystemEffects3> effects;ComPtr<IAudioProcessingObjectNotifications> notify;
    ComPtr<IAudioProcessingObjectRT> rt;ComPtr<IAudioProcessingObjectConfiguration> cfg;
    if(FAILED(apo.As(&effects))||FAILED(apo.As(&notify))||FAILED(apo.As(&rt))||FAILED(apo.As(&cfg)))return false;
    APOInitSystemEffects3 init{};
    init.APOInit.cbSize=sizeof(init);init.APOInit.clsid=CLSID_LJEQ_System;
    init.pDeviceCollection=wrong.Get();
    if(apo->Initialize(sizeof(init),reinterpret_cast<BYTE*>(&init))!=E_INVALIDARG)return false;
    init.pDeviceCollection=collection.Get();
    auto* simulated_collection=static_cast<Collection*>(collection.Get());
    // Partial COM outputs must not initialize the system object. Failed
    // initialization must remain retryable with a valid device collection.
    simulated_collection->count_result=S_FALSE;
    if(apo->Initialize(sizeof(init),reinterpret_cast<BYTE*>(&init))!=E_UNEXPECTED)return false;
    simulated_collection->count_result=S_OK;
    simulated_collection->item_result=S_FALSE;
    if(apo->Initialize(sizeof(init),reinterpret_cast<BYTE*>(&init))!=E_UNEXPECTED)return false;
    simulated_collection->item_result=S_OK;
    primary->set_flow_result(S_FALSE);
    if(apo->Initialize(sizeof(init),reinterpret_cast<BYTE*>(&init))!=E_UNEXPECTED)return false;
    primary->set_flow_result(S_OK);
    primary->set_id_result(S_FALSE);
    if(apo->Initialize(sizeof(init),reinterpret_cast<BYTE*>(&init))!=E_UNEXPECTED)return false;
    primary->set_id_result(S_OK);
    if(apo->Initialize(sizeof(init),reinterpret_cast<BYTE*>(&init))!=S_OK)return false;
    LPGUID ids=nullptr;UINT count=0;
    const auto list_hr=effects->GetEffectsList(&ids,&count,nullptr);
    const bool list_ok=list_hr==S_OK&&ids&&count==1&&ids[0]==LJEQ_EQUALIZER_EFFECT;
    CoTaskMemFree(ids);if(!list_ok)return false;
    AUDIO_SYSTEMEFFECT* list=nullptr;count=0;
    const auto ctl_hr=effects->GetControllableSystemEffectsList(&list,&count,nullptr);
    const bool ctl_ok=ctl_hr==S_OK&&list&&count==1;
    CoTaskMemFree(list);if(!ctl_ok)return false;
    APO_NOTIFICATION_DESCRIPTOR* descriptors=nullptr;DWORD descriptor_count=0;
    const auto desc_hr=notify->GetApoNotificationRegistrationInfo(&descriptors,&descriptor_count);
    const bool desc_ok=desc_hr==S_OK&&descriptors&&descriptor_count==1&&
        descriptors[0].type==APO_NOTIFICATION_TYPE_SYSTEM_EFFECTS_PROPERTY_CHANGE&&
        descriptors[0].audioSystemEffectsPropertyChange.device==device.Get()&&
        descriptors[0].audioSystemEffectsPropertyChange.propertyStoreContext==profile_context;
    if(descriptors&&descriptor_count==1&&descriptors[0].audioSystemEffectsPropertyChange.device)
        descriptors[0].audioSystemEffectsPropertyChange.device->Release();
    CoTaskMemFree(descriptors);if(!desc_ok)return false;
    ComPtr<IAudioMediaType> fmt;fmt.Attach(new(std::nothrow) Media(48000,2));if(!fmt)return false;
    std::array<float,960> x{},y{};
    for(unsigned i=0;i<480;++i)x[2*i]=x[2*i+1]=float(.1*std::sin(2*std::numbers::pi*i/48.));
    APO_CONNECTION_DESCRIPTOR a{},b{};a.pBuffer=reinterpret_cast<UINT_PTR>(x.data());b.pBuffer=reinterpret_cast<UINT_PTR>(y.data());
    a.u32MaxFrameCount=b.u32MaxFrameCount=480;a.pFormat=b.pFormat=fmt.Get();a.u32Signature=b.u32Signature=APO_CONNECTION_DESCRIPTOR_SIGNATURE;
    APO_CONNECTION_DESCRIPTOR* ins[]={&a};APO_CONNECTION_DESCRIPTOR* outs[]={&b};
    // Invalid output descriptors must fail before startup/profile work, and
    // must not poison a later valid host lock.
    b.u32MaxFrameCount=479;
    if(cfg->LockForProcess(1,ins,1,outs)!=E_INVALIDARG)return false;
    b.u32MaxFrameCount=480;
    ComPtr<IAudioMediaType> wrong_rate;wrong_rate.Attach(new(std::nothrow) Media(44100,2));if(!wrong_rate)return false;
    b.pFormat=wrong_rate.Get();
    if(cfg->LockForProcess(1,ins,1,outs)!=E_INVALIDARG)return false;
    b.pFormat=fmt.Get();
    if(cfg->LockForProcess(1,ins,0,nullptr)!=E_INVALIDARG)return false;
    if(cfg->LockForProcess(1,ins,1,outs)!=S_OK)return false;
    APO_CONNECTION_PROPERTY in{},out{};
    in.pBuffer=a.pBuffer;out.pBuffer=b.pBuffer;in.u32Signature=out.u32Signature=APO_CONNECTION_PROPERTY_SIGNATURE;
    in.u32ValidFrameCount=480;in.u32BufferFlags=BUFFER_VALID;
    APO_CONNECTION_PROPERTY* inputs[]={&in};APO_CONNECTION_PROPERTY* outputs[]={&out};
    auto measure=[&](double left,double right){
#if defined(_M_X64)
        // The audio engine owns the FP environment. Verify both FTZ/DAZ
        // states survive the real COM callback, including its status bits.
        const unsigned original=_mm_getcsr();
        for(unsigned mode:{0u,0x8040u}){
            const unsigned expected=(original&~0x8040u)|mode;
            _mm_setcsr(expected);
            rt->APOProcess(1,inputs,1,outputs);
            const bool restored=_mm_getcsr()==expected;
            _mm_setcsr(original);
            if(!restored)return false;
        }
#endif
        for(unsigned block=0;block<60;++block)rt->APOProcess(1,inputs,1,outputs);
        if(out.u32BufferFlags!=BUFFER_VALID||out.u32ValidFrameCount!=480)return false;
        double before=0,l=0,r=0;
        for(unsigned i=0;i<480;++i){before+=double(x[2*i])*x[2*i];l+=double(y[2*i])*y[2*i];r+=double(y[2*i+1])*y[2*i+1];}
        const auto dl=10*std::log10(l/before),dr=10*std::log10(r/before);
        if(std::abs(dl-left)>.03||std::abs(dr-right)>.03)std::cerr<<"CAPX PCM expected "<<left<<"/"<<right<<" measured "<<dl<<"/"<<dr<<"\n";
        return std::abs(dl-left)<.03&&std::abs(dr-right)<.03;
    };
    ComPtr<IPropertyStore> store;
    if(FAILED(PSCreateMemoryPropertyStore(IID_PPV_ARGS(store.GetAddressOf()))))return false;
    ljeq::wire::NativeProfile m{};m.sequence=1;m.domain=LJEQ_EQ_LR;
    if(ljeq_defaults(&m.first,sizeof(m.first))!=LJEQ_OK)return false;
    m.second=m.first;m.first.preamp_db=-6;m.second.preamp_db=-3;
    if(write_profile_property(store.Get(),primary_wire,m)!=S_OK)return false;
    APO_NOTIFICATION n{};n.type=APO_NOTIFICATION_TYPE_SYSTEM_EFFECTS_PROPERTY_CHANGE;
    auto& p=n.audioSystemEffectsPropertyChange;p.endpoint=foreign.Get();p.propertyStore=store.Get();
    p.propertyStoreContext=profile_context;p.propertyStoreType=AUDIO_SYSTEMEFFECTS_PROPERTYSTORE_TYPE_USER;p.propertyKey=profile_key;
    bool ok=measure(0,0);
    notify->HandleNotification(&n);ok=measure(0,0)&&ok;
    p.endpoint=device.Get();p.propertyKey.pid++;
    notify->HandleNotification(&n);ok=measure(0,0)&&ok;
    p.propertyKey=profile_key;
    // A valid packet must still be ignored when notification metadata
    // refers to another context or a non-user store.
    p.propertyStoreContext=GUID{};
    notify->HandleNotification(&n);ok=measure(0,0)&&ok;
    p.propertyStoreContext=profile_context;
    const auto original_type=p.propertyStoreType;
    // Exercise both real non-user CAPX stores. Avoid an out-of-range enum
    // conversion in the test itself (undefined behavior in portable C++).
    for(const auto type:{AUDIO_SYSTEMEFFECTS_PROPERTYSTORE_TYPE_DEFAULT,
                         AUDIO_SYSTEMEFFECTS_PROPERTYSTORE_TYPE_VOLATILE}){
        p.propertyStoreType=type;
        notify->HandleNotification(&n);ok=measure(0,0)&&ok;
    }
    p.propertyStoreType=original_type;
    p.propertyStore=nullptr;
    notify->HandleNotification(&n);ok=measure(0,0)&&ok;
    p.propertyStore=store.Get();
    // A returned pointer or populated state alone is not a complete
    // COM result. The same valid packet must not alter PCM until the
    // notification's endpoint is fully confirmed and active.
    auto* notification_endpoint=static_cast<Endpoint*>(device.Get());
    notification_endpoint->set_id_result(S_FALSE);
    notify->HandleNotification(&n);ok=measure(0,0)&&ok;
    notification_endpoint->set_id_result(S_OK);
    notification_endpoint->set_state_result(S_FALSE);
    notify->HandleNotification(&n);ok=measure(0,0)&&ok;
    notification_endpoint->set_state_result(S_OK);
    notification_endpoint->set_state(DEVICE_STATE_UNPLUGGED);
    notify->HandleNotification(&n);ok=measure(0,0)&&ok;
    notification_endpoint->set_state(DEVICE_STATE_ACTIVE);
    notification_endpoint->set_flow_result(S_FALSE);
    notify->HandleNotification(&n);ok=measure(0,0)&&ok;
    notification_endpoint->set_flow_result(S_OK);
    p.endpoint=capture.Get(); // same textual ID, but an input, not a render device
    notify->HandleNotification(&n);ok=measure(0,0)&&ok;
    p.endpoint=device.Get();
    notify->HandleNotification(&n);ok=measure(-6,-3)&&ok;
    m.sequence=2;m.domain=0;m.first.preamp_db=-9;
    ok=write_profile_property(store.Get(),primary_wire,m)==S_OK&&ok;
    notify->HandleNotification(&n);ok=measure(-9,-9)&&ok;
    {
        ComPtr<IPropertyStore> temp;
        if(PSCreateMemoryPropertyStore(IID_PPV_ARGS(temp.GetAddressOf()))!=S_OK)return false;
        ljeq::wire::PreviewRequest audition{m.sequence,GetTickCount64(),48000,2,ljeq::wire::PreviewAction::tone};
        audition.curve=m.first;audition.curve.preamp_db=-15;
        p.propertyStore=temp.Get();p.propertyKey=preview_key;
        if(write_preview_property(temp.Get(),primary_wire,audition)!=S_OK)return false;
        notify->HandleNotification(&n);ok=measure(-9,-9)&&ok; // wrong store type
        p.propertyStoreType=AUDIO_SYSTEMEFFECTS_PROPERTYSTORE_TYPE_VOLATILE;
        notify->HandleNotification(&n);ok=measure(-15,-15)&&ok;
        audition.action=ljeq::wire::PreviewAction::solo;audition.slot=0;audition.issued_ms=GetTickCount64();
        if(write_preview_property(temp.Get(),primary_wire,audition)!=S_OK)return false;
        notify->HandleNotification(&n);
        // The first default low shelf rejects this 1 kHz test tone.
        for(unsigned block=0;block<60;++block)rt->APOProcess(1,inputs,1,outputs);
        for(const auto sample:y)if(!std::isfinite(sample)||std::abs(sample)>.008f)return false;
        audition.action=ljeq::wire::PreviewAction::delta;audition.issued_ms=GetTickCount64();
        if(write_preview_property(temp.Get(),primary_wire,audition)!=S_OK)return false;
        notify->HandleNotification(&n);
        for(unsigned block=0;block<60;++block)rt->APOProcess(1,inputs,1,outputs);
        for(const auto sample:y)if(!std::isfinite(sample)||std::abs(sample)>.00001f)return false;
        audition.action=ljeq::wire::PreviewAction::match;audition.slot=300;audition.issued_ms=GetTickCount64();
        if(write_preview_property(temp.Get(),primary_wire,audition)!=S_OK)return false;
        notify->HandleNotification(&n);ok=measure(-12,-12)&&ok;
        audition.action=ljeq::wire::PreviewAction::cancel;audition.slot=0;audition.issued_ms=GetTickCount64();
        if(write_preview_property(temp.Get(),primary_wire,audition)!=S_OK)return false;
        notify->HandleNotification(&n);ok=measure(-9,-9)&&ok;
        p.propertyStore=store.Get();p.propertyKey=profile_key;p.propertyStoreType=original_type;
    }
    // Changed content at the already accepted sequence must not alter
    // running audio. A malformed property must also leave it unchanged.
    m.first.preamp_db=-12;
    ok=write_profile_property(store.Get(),primary_wire,m)==S_OK&&ok;
    notify->HandleNotification(&n);ok=measure(-9,-9)&&ok;
    PropertyValue malformed_live;
    ok=InitPropVariantFromString(L"invalid live profile",&malformed_live.value)==S_OK&&ok;
    ok=store->SetValue(profile_key,malformed_live.value)==S_OK&&store->Commit()==S_OK&&ok;
    notify->HandleNotification(&n);ok=measure(-9,-9)&&ok;
    m.sequence=1;m.first.preamp_db=-12;
    ok=write_profile_property(store.Get(),primary_wire,m)==S_OK&&ok;
    notify->HandleNotification(&n);ok=measure(-9,-9)&&ok;
    ok=apo->Reset()==S_OK&&measure(-9,-9)&&ok;
    // Identical channels have zero side signal. A rear-only mix therefore
    // leaves exactly the tap normalization, also after a host reset.
    m.sequence=3;m.first.preamp_db=0;m.dynamic.emplace();m.room={0,100,0};
    if(write_profile_property(store.Get(),primary_wire,m)!=S_OK)return false;
    ljeq::wire::NativeProfile checked_room{};
    if(startup_profile(store.Get(),primary_wire,48000,1,checked_room)!=E_INVALIDARG)return false;
    notify->HandleNotification(&n);
    const double room_db=-20*std::log10(1.44);
    ok=measure(room_db,room_db)&&apo->Reset()==S_OK&&measure(room_db,room_db)&&ok;
    m.sequence=4;m.bypass_effects=true;m.first.preamp_db=-12;m.first.balance=60;m.first.width=25;
    if(write_profile_property(store.Get(),primary_wire,m)!=S_OK)return false;
    notify->HandleNotification(&n);
    ok=measure(0,0)&&apo->Reset()==S_OK&&measure(0,0)&&ok;
    m.sequence=5;m.bypass_effects=false;m.first.preamp_db=0;m.first.balance=0;m.first.width=100;
    if(write_profile_property(store.Get(),primary_wire,m)!=S_OK)return false;
    notify->HandleNotification(&n);ok=measure(room_db,room_db)&&ok;
    m.sequence=6;m.room={};m.dynamic.reset();
    if(write_profile_property(store.Get(),primary_wire,m)!=S_OK)return false;
    notify->HandleNotification(&n);ok=measure(0,0)&&ok;
    ok=cfg->UnlockForProcess()==S_OK&&ok;
    // Restore the revision-1 fixture for the separate publisher tests.
    m.sequence=1;m.first.preamp_db=-12;
    if(write_profile_property(store.Get(),primary_wire,m)!=S_OK)return false;
    notify->HandleNotification(&n); // unlocked: ignored
    ok=cfg->LockForProcess(1,ins,1,outs)==S_OK&&measure(0,0)&&ok;
    ok=cfg->UnlockForProcess()==S_OK&&ok;
    ComPtr<IAudioSystemEffectsPropertyStore> simulated_store;
    auto* user_store=new(std::nothrow) UserStore(store.Get());
    simulated_store.Attach(user_store);
    if(!simulated_store)return false;
    // Keep context activation separate from opening the user store. A
    // successful read cannot authorize the publisher. Probing must not
    // create or overwrite a profile, even when the handle allows changes.
    {
        ComPtr<IPropertyStore> probe;
        HRESULT activation=S_OK;
        if(open_user_profile_store(device.Get(),STGM_READ,probe.GetAddressOf(),&activation)!=E_ACCESSDENIED||
           activation!=E_ACCESSDENIED||probe)return false;
        primary->provision(simulated_store.Get());
        user_store->open_result=HRESULT_FROM_WIN32(ERROR_NOT_FOUND);
        if(open_user_profile_store(device.Get(),STGM_READ,probe.GetAddressOf(),&activation)!=HRESULT_FROM_WIN32(ERROR_NOT_FOUND)||
           activation!=S_OK||probe)return false;
        user_store->open_result=S_OK;
        if(open_user_profile_store(device.Get(),STGM_READ,probe.GetAddressOf(),&activation)!=S_OK||
           activation!=S_OK||!probe)return false;
        probe.Reset();
        if(probe_profile_edit_access(device.Get())!=E_ACCESSDENIED)return false;
        user_store->writable=true;
        user_store->open_result=S_FALSE;
        if(probe_profile_edit_access(device.Get())!=E_UNEXPECTED)return false;
        user_store->open_result=S_OK;
        if(probe_profile_edit_access(device.Get())!=S_OK)return false;
        user_store->writable=false;
        ljeq::wire::NativeProfile unchanged{};
        if(read_profile_property(store.Get(),primary_wire,unchanged)!=S_OK||
           unchanged.sequence!=m.sequence||unchanged.first.preamp_db!=m.first.preamp_db)return false;
    }
    // Exercise the endpoint-bound editor client through the same CAPX
    // activation as a future authorized route, not a direct store injection.
    EndpointProfilePublisher publisher(primary_id);
    m.first.preamp_db=-12;
    ok=publisher.publish(device.Get(),48000,2,0,m.first,m.second)==E_ACCESSDENIED&&ok;
    ok=publisher.confirmed_revision()==0&&ok;
    user_store->writable=true;
    ok=publisher.publish(foreign.Get(),48000,2,0,m.first,m.second)==E_INVALIDARG&&ok;
    ok=publisher.publish(capture.Get(),48000,2,0,m.first,m.second)==E_INVALIDARG&&ok;
    primary->set_state(DEVICE_STATE_UNPLUGGED);
    ok=publisher.publish(device.Get(),48000,2,0,m.first,m.second)==HRESULT_FROM_WIN32(ERROR_DEVICE_NOT_CONNECTED)&&ok;
    primary->set_state(DEVICE_STATE_ACTIVE);
    // A disconnect during the writable store open must not enter the
    // publisher callback or reserve a revision. Release the lease.
    user_store->on_write=[&]{primary->set_state(DEVICE_STATE_UNPLUGGED);};
    ok=publisher.publish(device.Get(),48000,2,0,m.first,m.second)==HRESULT_FROM_WIN32(ERROR_DEVICE_NOT_CONNECTED)&&ok;
    user_store->on_write={};
    primary->set_state(DEVICE_STATE_ACTIVE);
    ljeq::wire::NativeProfile before_write{};
    ok=publisher.confirmed_revision()==0&&read_profile_property(store.Get(),primary_wire,before_write)==S_OK&&before_write.sequence==1&&ok;
    NativeWriterLease after_disconnect;
    ok=after_disconnect.acquire()==S_OK&&ok;
    after_disconnect.release();
    ok=publisher.publish(device.Get(),48000,2,0,m.first,m.second)==S_OK&&publisher.confirmed_revision()==2&&ok;
    ok=cfg->LockForProcess(1,ins,1,outs)==S_OK&&measure(-12,-12)&&ok;
    ok=cfg->UnlockForProcess()==S_OK&&ok;
    // Change the stored profile while unlocked: no notification needed.
    m.first.preamp_db=-6;m.second.preamp_db=-3;
    ok=publisher.publish(device.Get(),48000,2,LJEQ_EQ_LR,m.first,m.second)==S_OK&&publisher.confirmed_revision()==3&&ok;
    ok=cfg->LockForProcess(1,ins,1,outs)==S_OK&&measure(-6,-3)&&ok;
    ok=cfg->UnlockForProcess()==S_OK&&ok;
    // Live editor-side write followed by a synthetic host notification.
    ok=cfg->LockForProcess(1,ins,1,outs)==S_OK&&ok;
    m.first.preamp_db=-9;
    ok=publisher.publish(device.Get(),48000,2,0,m.first,m.second)==S_OK&&publisher.confirmed_revision()==4&&ok;
    notify->HandleNotification(&n);ok=measure(-9,-9)&&ok;
    ok=cfg->UnlockForProcess()==S_OK&&ok;
    // Exercise the actual coalescing control pump with a burst of slider edits.
    // Synthetic time keeps the test deterministic; no real-time wait or writes
    // to a real device. Only the newest of 500 pending edits is committed.
    // A second cooperating client cannot publish while the first owns the lease.
    EndpointProfilePublisher competing(primary_id);
    ok=competing.publish(device.Get(),48000,2,0,m.first,m.second)==HRESULT_FROM_WIN32(ERROR_BUSY)&&competing.confirmed_revision()==0&&ok;
    publisher.release_writer();
    ApoEditQueue queue(primary_id);
    ok=cfg->LockForProcess(1,ins,1,outs)==S_OK&&ok;
    for(unsigned i=0;i<500;++i){
        m.first.preamp_db=-double(i%24);
        ok=queue.enqueue(48000,2,0,m.first,m.second)&&ok;
    }
    auto bad=m.first;bad.preamp_db=3;
    ok=!queue.enqueue(48000,2,0,bad,m.second)&&queue.requested_ticket()==500&&ok;
    ok=queue.pump(device.Get(),1000)==S_OK&&queue.stored_ticket()==500&&queue.stored_revision()==5&&ok;
    notify->HandleNotification(&n);ok=measure(-19,-19)&&ok;
    m.first.preamp_db=-6;m.second.preamp_db=-3;
    ok=queue.enqueue(48000,2,LJEQ_EQ_LR,m.first,m.second)&&ok;
    ok=queue.wait_ms(1000)==30&&queue.wait_ms(1029)==1&&queue.wait_ms(999)==30&&ok;
    ok=queue.pump(device.Get(),1029)==S_FALSE&&queue.has_pending()&&ok;
    ok=queue.wait_ms(1030)==0&&queue.pump(device.Get(),1030)==S_OK&&queue.stored_ticket()==501&&queue.stored_revision()==6&&ok;
    notify->HandleNotification(&n);ok=measure(-6,-3)&&ok;
    // Denied writes fail without touching the stored revision.
    user_store->writable=false;
    ok=queue.enqueue(48000,2,0,m.first,m.second)&&ok;
    ok=queue.pump(device.Get(),1060)==E_ACCESSDENIED&&!queue.has_pending()&&queue.stored_ticket()==501&&ok;
    user_store->writable=true;
    user_store->open_result=S_FALSE;
    ComPtr<IPropertyStore> incomplete;
    ok=open_user_profile_store(device.Get(),STGM_READ,incomplete.GetAddressOf())==E_UNEXPECTED&&!incomplete&&ok;
    ok=queue.enqueue(48000,2,0,m.first,m.second)&&ok;
    ok=queue.pump(device.Get(),1090)==E_UNEXPECTED&&!queue.has_pending()&&queue.stored_revision()==6&&ok;
    user_store->open_result=S_OK;
    ok=queue.enqueue(48000,2,0,m.first,m.second)&&ok;
    queue.cancel();
    ok=queue.pump(device.Get(),1210)==S_FALSE&&queue.stored_revision()==6&&ok;
    // A permanent write failure has already released the lease.
    // Test availability without changing the profile.
    NativeWriterLease available;
    ok=available.acquire()==S_OK&&ok;
    available.release();
    queue.release_writer();
    ok=cfg->UnlockForProcess()==S_OK&&ok;
    // A competing queue retains only its newest edit through contention.
    // Repeated edits do not reset the retry timer or attempt budget.
    NativeWriterLease blocker;
    ok=blocker.acquire()==S_OK&&ok;
    ApoEditQueue waiting(primary_id);
    m.first.preamp_db=-8;
    ok=waiting.enqueue(48000,2,0,m.first,m.second)&&ok;
    ok=waiting.pump(device.Get(),2000)==HRESULT_FROM_WIN32(ERROR_BUSY)&&waiting.has_pending()&&ok;
    m.first.preamp_db=-10;
    ok=waiting.enqueue(48000,2,0,m.first,m.second)&&ok;
    ok=waiting.wait_ms(2000)==250&&waiting.wait_ms(2249)==1&&ok;
    ok=waiting.pump(device.Get(),2070)==S_FALSE&&waiting.has_pending()&&ok;
    ok=waiting.pump(device.Get(),2250)==HRESULT_FROM_WIN32(ERROR_BUSY)&&waiting.has_pending()&&ok;
    blocker.release();
    m.first.preamp_db=-11;
    ok=waiting.enqueue(48000,2,0,m.first,m.second)&&ok;
    ok=waiting.pump(device.Get(),2499)==S_FALSE&&waiting.has_pending()&&ok;
    ok=waiting.pump(device.Get(),2500)==S_OK&&waiting.stored_ticket()==3&&waiting.stored_revision()==7&&ok;
    ok=cfg->LockForProcess(1,ins,1,outs)==S_OK&&measure(-11,-11)&&ok;
    ok=cfg->UnlockForProcess()==S_OK&&ok;
    waiting.release_writer();
    // Persistent contention stops after three attempts, even during dragging.
    ok=blocker.acquire()==S_OK&&ok;
    ApoEditQueue exhausted(primary_id);
    for(unsigned attempt=0;attempt<3;++attempt){
        ok=exhausted.enqueue(48000,2,0,m.first,m.second)&&ok;
        ok=exhausted.pump(device.Get(),3000+250*attempt)==HRESULT_FROM_WIN32(ERROR_BUSY)&&ok;
    }
    ok=!exhausted.has_pending()&&exhausted.stored_revision()==0&&ok;
    blocker.release();
    ok=exhausted.pump(device.Get(),3750)==S_FALSE&&ok;
    // A corrupt persisted value may not mute the device or be overwritten.
    PropertyValue corrupt;
    ok=SUCCEEDED(InitPropVariantFromString(L"invalid snapshot",&corrupt.value))&&ok;
    ok=SUCCEEDED(store->SetValue(profile_key,corrupt.value))&&SUCCEEDED(store->Commit())&&ok;
    ok=publisher.publish(device.Get(),48000,2,0,m.first,m.second)==E_INVALIDARG&&publisher.confirmed_revision()==4&&ok;
    ok=cfg->LockForProcess(1,ins,1,outs)==S_OK&&measure(0,0)&&ok;
    ok=cfg->UnlockForProcess()==S_OK&&ok;
    // Advanced startup settings are a separate endpoint-bound property.
    // Use a flat static profile so the measured attenuation is dynamic only.
    m.sequence=8;m.domain=0;m.first.preamp_db=0;
    ok=write_profile_property(store.Get(),primary_wire,m)==S_OK&&ok;
    AdvancedProfile advanced{};advanced.peak_guard=true;
    advanced.bands[0]={sizeof(ljeq_dynamic_band_v1),1,1000.,1.,-40.,-9.,5.,100.};
    AdvancedBytes encoded{};
    const auto store_advanced=[&](std::u16string_view id,bool damage){
        const auto size=encode_advanced(id,advanced,encoded);
        if(!size)return false;
        if(damage)encoded[size-1]^=1;
        std::array<wchar_t,advanced_max*2+1> chars{};constexpr wchar_t hex[]=L"0123456789abcdef";
        for(std::size_t i=0;i<size;++i){chars[2*i]=hex[encoded[i]>>4];chars[2*i+1]=hex[encoded[i]&15];}
        PropertyValue value;
        return InitPropVariantFromString(chars.data(),&value.value)==S_OK&&store->SetValue(advanced_key,value.value)==S_OK&&store->Commit()==S_OK;
    };
    HNSTIME latency=0;
    publisher.release_writer();
    NativeWriterLease advanced_blocker;
    ok=advanced_blocker.acquire()==S_OK&&ok;
    ok=publish_endpoint_advanced(device.Get(),primary_id,48000,advanced)==HRESULT_FROM_WIN32(ERROR_BUSY)&&ok;
    advanced_blocker.release();
    ok=publish_endpoint_advanced(foreign.Get(),primary_id,48000,advanced)==E_INVALIDARG&&ok;
    ok=publish_endpoint_advanced(capture.Get(),primary_id,48000,advanced)==E_INVALIDARG&&ok;
    // Populated outputs with partial COM success are not authoritative.
    primary->set_id_result(S_FALSE);
    ok=publish_endpoint_advanced(device.Get(),primary_id,48000,advanced)==E_UNEXPECTED&&ok;
    primary->set_id_result(S_OK);
    primary->set_state_result(S_FALSE);
    ok=publish_endpoint_advanced(device.Get(),primary_id,48000,advanced)==E_UNEXPECTED&&ok;
    primary->set_state_result(S_OK);
    primary->set_state(DEVICE_STATE_UNPLUGGED);
    ok=publish_endpoint_advanced(device.Get(),primary_id,48000,advanced)==HRESULT_FROM_WIN32(ERROR_DEVICE_NOT_CONNECTED)&&ok;
    primary->set_state(DEVICE_STATE_ACTIVE);
    user_store->writable=false;
    ok=publish_endpoint_advanced(device.Get(),primary_id,48000,advanced)==E_ACCESSDENIED&&ok;
    user_store->writable=true;
    user_store->on_write=[&]{primary->set_state(DEVICE_STATE_UNPLUGGED);};
    ok=publish_endpoint_advanced(device.Get(),primary_id,48000,advanced)==HRESULT_FROM_WIN32(ERROR_DEVICE_NOT_CONNECTED)&&ok;
    user_store->on_write={};
    primary->set_state(DEVICE_STATE_ACTIVE);
    AdvancedProfile before_advanced{};
    ok=read_advanced_property(store.Get(),primary_wire,48000,before_advanced)==S_FALSE&&ok;
    ok=publish_endpoint_advanced(device.Get(),primary_id,48000,advanced)==S_OK&&ok;
    ok=publish_endpoint_advanced(device.Get(),primary_id,48000,advanced)==S_FALSE&&ok;
    ok=cfg->LockForProcess(1,ins,1,outs)==S_OK&&apo->GetLatency(&latency)==S_OK&&latency==6459&&measure(-9,-9)&&ok;
    // A provisioned CAPX store may temporarily become unavailable. Reject
    // partial COM success as well as hard failures; playback must stay flat
    // with zero added delay, and the original profile must recover on relock.
    ok=cfg->UnlockForProcess()==S_OK&&ok;
    // Startup must remain neutral for a stale or partially verified render
    // endpoint, even if the provisioned profile itself is still readable.
    primary->set_state(DEVICE_STATE_UNPLUGGED);
    ok=cfg->LockForProcess(1,ins,1,outs)==S_OK&&apo->GetLatency(&latency)==S_OK&&latency==0&&measure(0,0)&&ok;
    ok=cfg->UnlockForProcess()==S_OK&&ok;
    primary->set_state(DEVICE_STATE_ACTIVE);
    primary->set_flow_result(S_FALSE);
    ok=cfg->LockForProcess(1,ins,1,outs)==S_OK&&apo->GetLatency(&latency)==S_OK&&latency==0&&measure(0,0)&&ok;
    ok=cfg->UnlockForProcess()==S_OK&&ok;
    primary->set_flow_result(S_OK);
    ok=cfg->LockForProcess(1,ins,1,outs)==S_OK&&apo->GetLatency(&latency)==S_OK&&latency==6459&&measure(-9,-9)&&ok;
    ok=cfg->UnlockForProcess()==S_OK&&ok;
    // Modify the static snapshot at the advanced store open, retaining its
    // revision. The current lock must fall back to neutral, not mix profiles.
    ljeq::wire::NativeProfile saved_startup{};
    ok=read_profile_property(store.Get(),primary_wire,saved_startup)==S_OK&&ok;
    user_store->replacement=saved_startup;
    user_store->replacement.first.preamp_db=-4;
    user_store->reads_until_change=2;
    ok=cfg->LockForProcess(1,ins,1,outs)==S_OK&&apo->GetLatency(&latency)==S_OK&&latency==0&&measure(0,0)&&ok;
    ok=cfg->UnlockForProcess()==S_OK&&ok;
    ok=user_store->reads_until_change==0&&ok;
    ljeq::wire::NativeProfile observed_startup{};
    ok=read_profile_property(store.Get(),primary_wire,observed_startup)==S_OK&&
        observed_startup.sequence==saved_startup.sequence&&observed_startup.first.preamp_db==-4&&ok;
    ok=write_profile_property(store.Get(),primary_wire,saved_startup)==S_OK&&ok;
    ok=cfg->LockForProcess(1,ins,1,outs)==S_OK&&apo->GetLatency(&latency)==S_OK&&latency==6459&&measure(-9,-9)&&ok;
    ok=cfg->UnlockForProcess()==S_OK&&ok;
    // Disconnect during each of the three store opens, not just before
    // LockForProcess. The post-read identity check must reject the stale
    // snapshot and discard any partially configured advanced effects.
    for(unsigned disconnect_at:{1u,2u,3u}){
        unsigned reads=0;
        user_store->on_read=[&]{
            if(++reads==disconnect_at)primary->set_state(DEVICE_STATE_UNPLUGGED);
        };
        ok=cfg->LockForProcess(1,ins,1,outs)==S_OK&&apo->GetLatency(&latency)==S_OK&&latency==0&&measure(0,0)&&ok;
        ok=cfg->UnlockForProcess()==S_OK&&ok;
        user_store->on_read={};
        ok=reads==disconnect_at&&ok;
        primary->set_state(DEVICE_STATE_ACTIVE);
        ok=cfg->LockForProcess(1,ins,1,outs)==S_OK&&apo->GetLatency(&latency)==S_OK&&latency==6459&&measure(-9,-9)&&ok;
        ok=cfg->UnlockForProcess()==S_OK&&ok;
        ljeq::wire::NativeProfile retained{};
        ok=read_profile_property(store.Get(),primary_wire,retained)==S_OK&&retained.sequence==saved_startup.sequence&&
            retained.first.preamp_db==saved_startup.first.preamp_db&&ok;
        AdvancedProfile retained_advanced{};
        ok=read_advanced_property(store.Get(),primary_wire,48000,retained_advanced)==S_OK&&
            retained_advanced.peak_guard&&retained_advanced.bands[0].enabled&&ok;
    }
    for(const HRESULT unavailable:{E_ACCESSDENIED,S_FALSE,HRESULT_FROM_WIN32(ERROR_NOT_FOUND)}){
        user_store->open_result=unavailable;
        ok=cfg->LockForProcess(1,ins,1,outs)==S_OK&&apo->GetLatency(&latency)==S_OK&&latency==0&&measure(0,0)&&ok;
        ok=cfg->UnlockForProcess()==S_OK&&ok;
        user_store->open_result=S_OK;
        ok=cfg->LockForProcess(1,ins,1,outs)==S_OK&&apo->GetLatency(&latency)==S_OK&&latency==6459&&measure(-9,-9)&&ok;
        ok=cfg->UnlockForProcess()==S_OK&&ok;
    }
    ok=cfg->LockForProcess(1,ins,1,outs)==S_OK&&apo->GetLatency(&latency)==S_OK&&latency==6459&&measure(-9,-9)&&ok;
    // A changed advanced property cannot change an active stream's delay.
    advanced.peak_guard=false;advanced.bands[0].enabled=0;
    ok=publish_endpoint_advanced(device.Get(),primary_id,48000,advanced)==S_OK&&ok;
    p.propertyKey=advanced_key;notify->HandleNotification(&n);p.propertyKey=profile_key;
    ok=apo->GetLatency(&latency)==S_OK&&latency==6459&&measure(-9,-9)&&ok;
    ok=cfg->UnlockForProcess()==S_OK&&ok;
    ok=cfg->LockForProcess(1,ins,1,outs)==S_OK&&apo->GetLatency(&latency)==S_OK&&latency==0&&measure(0,0)&&ok;
    ok=cfg->UnlockForProcess()==S_OK&&ok;
    advanced.peak_guard=true;advanced.bands[0].enabled=1;
    // A valid advanced property alone must not revive processing when its
    // accompanying static profile has been corrupted. Recover on next lock
    // after restoring a valid static profile, without rewriting either store.
    ok=publish_endpoint_advanced(device.Get(),primary_id,48000,advanced)==S_OK&&ok;
    ok=store->SetValue(profile_key,corrupt.value)==S_OK&&store->Commit()==S_OK&&ok;
    ok=cfg->LockForProcess(1,ins,1,outs)==S_OK&&apo->GetLatency(&latency)==S_OK&&latency==0&&measure(0,0)&&ok;
    ok=cfg->UnlockForProcess()==S_OK&&ok;
    m.sequence=9;
    ok=write_profile_property(store.Get(),primary_wire,m)==S_OK&&ok;
    ok=cfg->LockForProcess(1,ins,1,outs)==S_OK&&apo->GetLatency(&latency)==S_OK&&latency==6459&&measure(-9,-9)&&ok;
    ok=cfg->UnlockForProcess()==S_OK&&ok;
    for(bool damaged:{false,true}){
        ok=store_advanced(damaged?primary_wire:std::u16string_view(u"foreign endpoint"),damaged)&&ok;
        ok=publish_endpoint_advanced(device.Get(),primary_id,48000,advanced)==E_INVALIDARG&&ok;
        ok=cfg->LockForProcess(1,ins,1,outs)==S_OK&&apo->GetLatency(&latency)==S_OK&&latency==0&&measure(0,0)&&ok;
        ok=cfg->UnlockForProcess()==S_OK&&ok;
    }
    // Use a fresh endpoint-bound queue, not a second writer, for advanced
    // settings. Clear the deliberately damaged advanced fixture first.
    advanced={};
    ok=store_advanced(primary_wire,false)&&ok;
    ApoEditQueue unified(primary_id);
    ok=unified.publish_advanced(device.Get(),48000,2,advanced)==E_UNEXPECTED&&ok;
    ok=unified.enqueue(48000,2,0,m.first,m.second)&&ok;
    ok=unified.publish_advanced(device.Get(),48000,2,advanced)==HRESULT_FROM_WIN32(ERROR_BUSY)&&ok;
    ok=unified.pump(device.Get(),4000)==S_OK&&unified.stored_revision()==10&&ok;
    advanced.peak_guard=true;
    advanced.bands[0]={sizeof(ljeq_dynamic_band_v1),1,1000.,1.,-40.,-9.,5.,100.};
    ok=unified.publish_advanced(device.Get(),48000,2,advanced)==S_OK&&ok;
    ok=unified.publish_advanced(device.Get(),48000,2,advanced)==S_FALSE&&ok;
    ok=publish_endpoint_advanced(device.Get(),primary_id,48000,advanced)==HRESULT_FROM_WIN32(ERROR_BUSY)&&ok;
    ok=cfg->LockForProcess(1,ins,1,outs)==S_OK&&apo->GetLatency(&latency)==S_OK&&latency==6459&&measure(-9,-9)&&ok;
    ok=cfg->UnlockForProcess()==S_OK&&ok;
    // The same revision with different static settings must also block an
    // advanced write. Preserve both the foreign snapshot and advanced value.
    ljeq::wire::NativeProfile same_revision{};
    ok=read_profile_property(store.Get(),primary_wire,same_revision)==S_OK&&same_revision.sequence==10&&ok;
    same_revision.first.preamp_db=-4;
    ok=write_profile_property(store.Get(),primary_wire,same_revision)==S_OK&&ok;
    auto different_advanced=advanced;different_advanced.peak_guard=false;
    ok=unified.publish_advanced(device.Get(),48000,2,different_advanced)==HRESULT_FROM_WIN32(ERROR_REVISION_MISMATCH)&&ok;
    AdvancedProfile unchanged_advanced{};
    ok=read_advanced_property(store.Get(),primary_wire,48000,unchanged_advanced)==S_OK&&unchanged_advanced.peak_guard&&ok;
    ljeq::wire::NativeProfile unchanged_static{};
    ok=read_profile_property(store.Get(),primary_wire,unchanged_static)==S_OK&&unchanged_static.sequence==10&&
        unchanged_static.first.preamp_db==-4&&ok;
    // A foreign revision change invalidates the queue's ownership evidence.
    m.sequence=11;
    ok=write_profile_property(store.Get(),primary_wire,m)==S_OK&&ok;
    ok=unified.publish_advanced(device.Get(),48000,2,advanced)==HRESULT_FROM_WIN32(ERROR_REVISION_MISMATCH)&&ok;
    unified.release_writer();
    // Exercise every editor band through the *system* CLSID and the actual
    // endpoint-scoped CAPX publisher, not ILjeqTrialControl or the external EQ.
    // Keep one processing lock throughout all edits. The host notifications
    // are synthetic: this verifies PCM, not audiodg or physical activation.
    advanced={};
    if(!store_advanced(primary_wire,false))return false;
    ljeq_settings_v1 flat{};
    if(!ljeq::test::apo_flat(flat))return false;
    ApoEditQueue sixteen(primary_id);
    uint64_t tick=5000;
    const auto publish_live=[&](const ljeq_settings_v1& left,const ljeq_settings_v1& right,
                                 const ljeq::wire::NativeBands& bands={}){
        const auto previous=sixteen.stored_revision();
        const bool sent=sixteen.enqueue(48000,2,LJEQ_EQ_LR,left,right,bands)&&
            sixteen.pump(device.Get(),tick)==S_OK&&
            sixteen.stored_revision()>previous&&
            sixteen.stored_ticket()==sixteen.requested_ticket();
        tick+=70;
        if(sent)notify->HandleNotification(&n);
        return sent;
    };
    if(!publish_live(flat,flat)||cfg->LockForProcess(1,ins,1,outs)!=S_OK)return false;
    // Continuous phase across host buffers, with a settling interval and a
    // measurement window containing whole cycles of each integer-Hz tone.
    const auto measure_band=[&](double hz,double expected_l,double expected_r,double amplitude=.05){
        constexpr unsigned settle=100,measured=100,frames=480;
        double input_energy=0,left_energy=0,right_energy=0;
        for(unsigned block=0;block<settle+measured;++block){
            for(unsigned i=0;i<frames;++i){
                const auto v=static_cast<float>(amplitude*std::sin(2*std::numbers::pi*hz*(block*frames+i)/48000.));
                x[2*i]=x[2*i+1]=v;
            }
            in.u32BufferFlags=BUFFER_VALID;in.u32ValidFrameCount=frames;
            rt->APOProcess(1,inputs,1,outputs);
            if(out.u32BufferFlags!=BUFFER_VALID||out.u32ValidFrameCount!=frames)return false;
            if(block<settle)continue;
            for(unsigned i=0;i<frames;++i){
                const double l=y[2*i],r=y[2*i+1],v=x[2*i];
                if(!std::isfinite(l)||!std::isfinite(r))return false;
                input_energy+=v*v;left_energy+=l*l;right_energy+=r*r;
            }
        }
        if(input_energy<=0||left_energy<=0||right_energy<=0)return false;
        const auto l=10*std::log10(left_energy/input_energy),r=10*std::log10(right_energy/input_energy);
        if(std::abs(l-expected_l)>.08||std::abs(r-expected_r)>.08){
            std::cerr<<"System APO "<<hz<<" Hz: expected "<<expected_l<<"/"<<expected_r
                <<" dB, measured "<<l<<"/"<<r<<" dB\n";
            return false;
        }
        return true;
    };
    if(!ljeq::test::check_apo_bands(flat,publish_live,measure_band,
            [&]{return apo->Reset()==S_OK;},
            [&]{return cfg->UnlockForProcess()==S_OK&&cfg->LockForProcess(1,ins,1,outs)==S_OK;}))return false;
    // Change static and dynamic gain in one live notification. A rejected
    // slot must leave both channels untouched, including after Reset/relock.
    ljeq::wire::NativeBands bank{};
    bank[15]={sizeof(ljeq_dynamic_band_v1),1,1000.,1.,-60.,-9.,5.,100.};
    auto attenuated=flat;attenuated.preamp_db=-3;
    if(!publish_live(attenuated,flat,bank)||!measure_band(1000,-12,-9))return false;
    auto invalid_bank=bank;invalid_bank[15].hz=0;
    if(sixteen.enqueue(48000,2,LJEQ_EQ_LR,flat,flat,invalid_bank)||sixteen.has_pending()||
       apo->Reset()!=S_OK||!measure_band(1000,-12,-9)||cfg->UnlockForProcess()!=S_OK||
       cfg->LockForProcess(1,ins,1,outs)!=S_OK||!measure_band(1000,-12,-9))return false;
    if(!publish_live(flat,flat)||!measure_band(1000,0,0)||
       apo->GetLatency(&latency)!=S_OK||latency||cfg->UnlockForProcess()!=S_OK)return false;
    std::cout<<"OK: live CAPX static + dynamic -12/-9 dB, reset, relock and clear without added delay\n";
    sixteen.release_writer();
    std::cout<<"OK: 16 CAPX bands, +/-6 dB edits with shared margin, stacked bass after reset and relock\n";
    primary->provision(nullptr);
    publisher.release_writer();
    ok=worker_test()&&ok;
    // Discovery-only initialization may enumerate but must never lock audio.
    ComPtr<IAudioProcessingObject> discovery;
    if(FAILED(f->CreateInstance(nullptr,IID_PPV_ARGS(discovery.GetAddressOf()))))return false;
    init.InitializeForDiscoveryOnly=TRUE;
    if(discovery->Initialize(sizeof(init),reinterpret_cast<BYTE*>(&init))!=S_OK)return false;
    ComPtr<IAudioProcessingObjectConfiguration> discovery_cfg;
    if(FAILED(discovery.As(&discovery_cfg))||discovery_cfg->LockForProcess(1,ins,1,outs)!=E_UNEXPECTED)return false;
    return ok;
}
// Exercise the actual COM callback, not merely the portable engine, at all
// standard supported music rates. Block partition and buffer aliasing must
// not change a settled 16-band response.
bool format_matrix(GetFactory get){
    constexpr unsigned total=4096;
    unsigned cases=0;
    for(unsigned rate:{44100u,48000u,88200u,96000u,176400u,192000u})for(unsigned channels:{1u,2u}){
        ComPtr<IClassFactory> factory;ComPtr<IAudioProcessingObject> apo;
        ComPtr<IAudioProcessingObjectRT> rt;ComPtr<IAudioProcessingObjectConfiguration> cfg;
        ComPtr<ILjeqTrialControl> control;
        if(FAILED(get(CLSID_LJEQ_Trial,IID_PPV_ARGS(factory.GetAddressOf())))||
           FAILED(factory->CreateInstance(nullptr,IID_PPV_ARGS(apo.GetAddressOf())))||
           FAILED(apo.As(&rt))||FAILED(apo.As(&cfg))||FAILED(apo.As(&control))||apo->Initialize(0,nullptr)!=S_OK)return false;
        ComPtr<IAudioMediaType> fmt;fmt.Attach(new(std::nothrow) Media(rate,static_cast<WORD>(channels)));if(!fmt)return false;
        std::array<float,total*2> source{},reference{},alias{};
        for(unsigned i=0;i<total;++i){
            source[i*channels]=float(.025*std::sin(2*std::numbers::pi*997*i/rate)+.015*std::cos(2*std::numbers::pi*47*i/rate));
            if(channels==2)source[i*2+1]=0.f;
        }
        APO_CONNECTION_DESCRIPTOR a{},b{};
        a.pBuffer=reinterpret_cast<UINT_PTR>(source.data());b.pBuffer=reinterpret_cast<UINT_PTR>(reference.data());
        a.u32MaxFrameCount=b.u32MaxFrameCount=total;a.pFormat=b.pFormat=fmt.Get();
        a.u32Signature=b.u32Signature=APO_CONNECTION_DESCRIPTOR_SIGNATURE;
        APO_CONNECTION_DESCRIPTOR* ins[]={&a};APO_CONNECTION_DESCRIPTOR* outs[]={&b};
        if(cfg->LockForProcess(1,ins,1,outs)!=S_OK)return false;
        // A neutral APO must preserve every representable 24-bit PCM value
        // delivered in the host's Float32 buffers, even near the noise floor
        // and full scale. No assertion about the upstream mixer or DAC.
        {
            HNSTIME latency=-1;
            if(apo->GetLatency(&latency)!=S_OK||latency!=0)return false;
            std::array<float,total*2> original{},result{};
            uint32_t rng=0x7137a991u;
            constexpr int32_t edge[]={-8388608,-8388607,-2,-1,0,1,2,8388606,8388607};
            for(unsigned i=0;i<total*channels;++i){
                rng^=rng<<13;rng^=rng>>17;rng^=rng<<5;
                const int32_t value=i<sizeof(edge)/sizeof(edge[0])?edge[i]:
                    static_cast<int32_t>(rng&0xffffffu)-8388608;
                original[i]=static_cast<float>(value)/8388608.f;
            }
            APO_CONNECTION_PROPERTY in{},out{};
            in.u32Signature=out.u32Signature=APO_CONNECTION_PROPERTY_SIGNATURE;
            APO_CONNECTION_PROPERTY* inputs[]={&in};APO_CONNECTION_PROPERTY* outputs[]={&out};
            auto verify=[&](float* src,float* dst,unsigned frames,unsigned offset){
                in.pBuffer=reinterpret_cast<UINT_PTR>(src);out.pBuffer=reinterpret_cast<UINT_PTR>(dst);
                in.u32ValidFrameCount=frames;in.u32BufferFlags=BUFFER_VALID;
                rt->APOProcess(1,inputs,1,outputs);
                if(out.u32ValidFrameCount!=frames||out.u32BufferFlags!=BUFFER_VALID)return false;
                for(unsigned i=0;i<frames*channels;++i)if(dst[i]!=original[offset*channels+i]){
                    std::cerr<<"Neutral APO changed 24-bit PCM at "<<rate<<" Hz, "<<channels<<" ch, sample "<<offset*channels+i<<"\n";return false;
                }
                return true;
            };
            if(!verify(original.data(),result.data(),total,0))return false;
            result=original;
            for(unsigned start=0;start<total;){
                const auto frames=std::min(127u,total-start);
                auto* data=result.data()+start*channels;
                if(!verify(data,data,frames,start))return false;
                start+=frames;
            }
        }
        ljeq_settings_v1 s{};if(ljeq_defaults(&s,sizeof(s))!=LJEQ_OK)return false;
        s.count=16;s.preamp_db=-3;
        for(unsigned i=0;i<16;++i){
            s.bands[i].hz=30*std::pow(600.,double(i)/15);
            s.bands[i].gain_db=(i%2?2.:-2.);s.bands[i].q=1.;s.bands[i].slope=.85;
            s.bands[i].kind=LJEQ_BELL;s.bands[i].enabled=1;
        }
        ljeq::wire::Bytes packet{};const auto size=static_cast<UINT32>(ljeq::wire::encode(s,1,packet));
        if(!size||control->SubmitProfile(size,packet.data())!=S_OK||apo->Reset()!=S_OK)return false;
        APO_CONNECTION_PROPERTY in{},out{};in.u32Signature=out.u32Signature=APO_CONNECTION_PROPERTY_SIGNATURE;
        APO_CONNECTION_PROPERTY* inputs[]={&in};APO_CONNECTION_PROPERTY* outputs[]={&out};
        const auto block=[&](float* x,float* y,unsigned frames){
            in.pBuffer=reinterpret_cast<UINT_PTR>(x);out.pBuffer=reinterpret_cast<UINT_PTR>(y);
            in.u32ValidFrameCount=frames;in.u32BufferFlags=BUFFER_VALID;
            rt->APOProcess(1,inputs,1,outputs);
            return out.u32BufferFlags==BUFFER_VALID&&out.u32ValidFrameCount==frames;
        };
        if(!block(source.data(),reference.data(),total))return false;
        double energy=0,difference=0;
        for(unsigned i=0;i<total;++i){
            const auto v=reference[i*channels];if(!std::isfinite(v)||std::abs(v)>1.f)return false;
            energy+=double(v)*v;const double d=v-source[i*channels];difference+=d*d;
            if(channels==2&&reference[i*2+1]!=0.f)return false;
        }
        if(energy<=0||difference<=1e-8)return false;
        for(unsigned stride:{64u,127u,256u,1024u,4096u}){
            if(apo->Reset()!=S_OK)return false;
            alias=source;
            for(unsigned start=0;start<total;){
                const auto frames=std::min(stride,total-start);
                auto* data=alias.data()+start*channels;
                if(!block(data,data,frames))return false;
                start+=frames;
            }
            for(unsigned i=0;i<total*channels;++i)if(!std::isfinite(alias[i])||std::abs(alias[i]-reference[i])>2e-6f){
                std::cerr<<"APO format matrix mismatch: "<<rate<<" Hz, "<<channels<<" ch, "<<stride<<" frames, sample "<<i<<"\n";return false;
            }
            ++cases;
        }
        if(cfg->UnlockForProcess()!=S_OK)return false;
    }
    std::cout<<"OK: "<<cases<<" COM APO format/alias/block partition cases with 16 active filters\n";
    return true;
}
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
    // Exercise the SDK V2 layout on the actual COM callback, including
    // independent versions on each side. A stale result cannot pass.
    for(unsigned mask:{1u,2u,3u}){
        APO_CONNECTION_PROPERTY_V2 vi{},vo{};
        vi.property=in;vo.property=out;
        vi.property.u32Signature=vo.property.u32Signature=APO_CONNECTION_PROPERTY_V2_SIGNATURE;
        vi.u64QPCTime=123456789;vo.u64QPCTime=987654321;
        auto* src=(mask&1)?&vi.property:&in;
        auto* dst=(mask&2)?&vo.property:&out;
        dst->u32BufferFlags=BUFFER_INVALID;dst->u32ValidFrameCount=0;
        y.fill(1.f);
        rt->APOProcess(1,&src,1,&dst);
        ok=ok&&dst->u32ValidFrameCount==480&&dst->u32BufferFlags==BUFFER_VALID&&x==y&&
            vi.u64QPCTime==123456789&&vo.u64QPCTime==987654321;
    }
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
    ok=SUCCEEDED(cfg->UnlockForProcess())&&ok;
    // Advanced guard is opt-in, local-only, and changes delay only between locks.
    ComPtr<ILjeqTrialAdvanced> advanced;
    if(FAILED(apo.As(&advanced))||advanced->ConfigurePeakGuard(2,-1,100)!=E_INVALIDARG||
       advanced->ConfigurePeakGuard(1,-13,100)!=E_INVALIDARG||
       advanced->ConfigurePeakGuard(1,-1,100)!=S_OK)return false;
    ljeq_settings_v1 flat{};if(ljeq_defaults(&flat,sizeof(flat))!=LJEQ_OK)return false;
    if(cfg->LockForProcess(1,in_desc,1,out_desc)!=S_OK)return false;
    HNSTIME latency=0;
    ok=apo->GetLatency(&latency)==S_OK&&latency==6459&&ok; // ceil(31 / 48000 * 1e7)
    ok=advanced->ConfigurePeakGuard(0,-1,100)==E_UNEXPECTED&&ok;
    const auto flat_size=static_cast<UINT32>(ljeq::wire::encode(flat,4,packet));
    if(!flat_size||control->SubmitProfile(flat_size,packet.data())!=S_OK)return false;
    x.fill(0.f);
    for(unsigned i=0;i<60;++i)rt->APOProcess(1,inputs,1,outputs);
    ok=apo->Reset()==S_OK&&apo->GetLatency(&latency)==S_OK&&latency==6459&&ok;
    x[0]=.1f;x[1]=-.1f;
    rt->APOProcess(1,inputs,1,outputs);
    ok=out.u32BufferFlags==BUFFER_VALID&&out.u32ValidFrameCount==480&&
        std::abs(y[62]-.1f)<1e-6f&&std::abs(y[63]+.1f)<1e-6f&&ok;
    for(unsigned i=0;i<62;++i)ok=y[i]==0.f&&ok;
    // Full-scale alternating input must remain within the selected ceiling.
    for(unsigned i=0;i<480;++i)x[2*i]=x[2*i+1]=(i%2)?-1.f:1.f;
    for(unsigned i=0;i<60;++i)rt->APOProcess(1,inputs,1,outputs);
    for(float sample:y)ok=std::isfinite(sample)&&std::abs(sample)<=std::pow(10.,-1./20.)+1e-6&&ok;
    // Sub-ceiling samples can still exceed the requested ceiling at a
    // fractional sample time. Verify post-APO PCM, including block seams.
    if(cfg->UnlockForProcess()!=S_OK||advanced->ConfigurePeakGuard(1,-3,100)!=S_OK||
       cfg->LockForProcess(1,in_desc,1,out_desc)!=S_OK)return false;
    ok=apo->GetLatency(&latency)==S_OK&&latency==6459&&ok;
    for(unsigned i=0;i<480;++i){x[2*i]=i%4<2?.65f:-.65f;x[2*i+1]=-.5f*x[2*i];}
    ljeq::OversampledPeak meter;ljeq::OversampledPeak::Peaks peak{};
    const double ceiling=std::pow(10.,-3./20.);
    ok=meter.measure(x,480,2,peak)&&peak.left>ceiling&&ok;
    meter.reset();
    for(unsigned i=0;i<4;++i){
        rt->APOProcess(1,inputs,1,outputs);
        ok=out.u32BufferFlags==BUFFER_VALID&&out.u32ValidFrameCount==480&&
            meter.measure(y,480,2,peak)&&peak.left>.5&&peak.left<=ceiling+1e-7&&
            std::abs(peak.right-.5*peak.left)<1e-6&&ok;
    }
    ok=cfg->UnlockForProcess()==S_OK&&advanced->ConfigurePeakGuard(0,-1,100)==S_OK&&ok;
    if(cfg->LockForProcess(1,in_desc,1,out_desc)!=S_OK)return false;
    ok=apo->GetLatency(&latency)==S_OK&&latency==0&&ok;
    x.fill(0.f);x[0]=.1f;x[1]=-.1f;
    rt->APOProcess(1,inputs,1,outputs);
    ok=out.u32BufferFlags==BUFFER_VALID&&x==y&&ok;
    // Dynamic EQ is independent of the static profile and opt-in.
    ComPtr<ILjeqTrialDynamic> dynamic;
    if(FAILED(apo.As(&dynamic)))return false;
    ljeq_dynamic_band_v1 band{sizeof(ljeq_dynamic_band_v1),1,1000.,1.,-40.,-9.,5.,100.};
    ok=dynamic->SetDynamicBand(16,&band)==E_INVALIDARG&&dynamic->SetDynamicBand(0,nullptr)==E_INVALIDARG&&ok;
    for(unsigned i=0;i<480;++i){x[2*i]=float(.25*std::sin(2*std::numbers::pi*i/48.));x[2*i+1]=-.5f*x[2*i];}
    ok=std::abs(measure())<.03&&ok;
    ok=dynamic->SetDynamicBand(0,&band)==S_OK&&std::abs(measure()+9)<.10&&ok;
    ok=apo->Reset()==S_OK&&std::abs(measure()+9)<.10&&ok;
    ok=cfg->UnlockForProcess()==S_OK&&ok;
    if(cfg->LockForProcess(1,in_desc,1,out_desc)!=S_OK)return false;
    ok=std::abs(measure()+9)<.10&&ok;
    band.enabled=0;
    ok=dynamic->SetDynamicBand(0,&band)==S_OK&&std::abs(measure())<.03&&ok;
    return SUCCEEDED(cfg->UnlockForProcess())&&ok;
}
}
int wmain(int argc,wchar_t** argv){
    if(argc!=2&&argc!=3)return 2;
    // Only this disposable test host may adjust its own working-set quota.
    // Do not change audiodg, the system APO, or OS security policy.
    if(argc==3){
        if(std::wstring_view(argv[2])!=L"--resident-lab")return 2;
        const auto process=GetCurrentProcess();
        SIZE_T minimum=0,maximum=0;
        if(!GetProcessWorkingSetSize(process,&minimum,&maximum)){
            std::cerr<<"Resident lab: GetProcessWorkingSetSize failed "<<GetLastError()<<"\n";return 1;
        }
        std::cout<<"Resident lab original working set: "<<minimum<<" / "<<maximum<<" bytes\n";
        constexpr SIZE_T budget=4u*1024u*1024u;
        if(minimum<budget){
            if(!SetProcessWorkingSetSize(process,budget,(std::max)(maximum,budget*2))){
                std::cerr<<"Resident lab: SetProcessWorkingSetSize failed "<<GetLastError()<<"\n";return 1;
            }
        }
        if(!GetProcessWorkingSetSize(process,&minimum,&maximum)||minimum<budget){
            std::cerr<<"Resident lab: requested working-set budget not granted\n";return 1;
        }
        std::cout<<"Resident lab granted working set: "<<minimum<<" / "<<maximum<<" bytes\n";
    }
    HMODULE dll=LoadLibraryExW(argv[1],nullptr,LOAD_LIBRARY_SEARCH_DLL_LOAD_DIR|LOAD_LIBRARY_SEARCH_SYSTEM32);
    if(!dll)return 1;
    auto get=reinterpret_cast<GetFactory>(GetProcAddress(dll,"DllGetClassObject"));
    auto unload=reinterpret_cast<HRESULT(WINAPI*)()>(GetProcAddress(dll,"DllCanUnloadNow"));
    const auto apartment=CoInitializeEx(nullptr,COINIT_MULTITHREADED);
    const bool ok=SUCCEEDED(apartment)&&get&&unload&&test(get)&&system_test(get)&&format_matrix(get)&&unload()==S_OK;
    if(SUCCEEDED(apartment))CoUninitialize();
    FreeLibrary(dll);std::cout<<(ok?"OK":"FAIL")<<" SDK PCM and CAPX system-host fixture: discovery, live gain changes, foreign endpoint/replay rejection, reset and relock\n";return ok?0:1;
}
