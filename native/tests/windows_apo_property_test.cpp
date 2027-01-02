#include "../windows/apo_advanced_property.hpp"
#include "../windows/endpoint_interface_match.hpp"
#include "../windows/native_preflight.hpp"
#include <ljeq/direct_effect.hpp>
#include <iostream>
#include <cmath>
#include <numbers>
#include <stdexcept>
#include <atomic>
#include <functional>
using namespace ljeq;
using namespace ljeq::windows;
void check(bool ok){if(!ok)throw std::runtime_error("CAPX property regression");}
// Fault injection over a memory-only store: no real endpoint or registry.
// SetValue can fail before persistence; Commit can fail after persistence.
class FaultStore final:public IPropertyStore {
    std::atomic<ULONG> refs{1};
    Microsoft::WRL::ComPtr<IPropertyStore> inner;
public:
    bool fail_set=false,fail_commit=false;
    std::function<void()> on_advanced_read;
    explicit FaultStore(IPropertyStore* store):inner(store){}
    HRESULT STDMETHODCALLTYPE QueryInterface(REFIID iid,void** out) override {
        if(!out)return E_POINTER;*out=nullptr;
        if(iid!=__uuidof(IUnknown)&&iid!=__uuidof(IPropertyStore))return E_NOINTERFACE;
        *out=static_cast<IPropertyStore*>(this);AddRef();return S_OK;
    }
    ULONG STDMETHODCALLTYPE AddRef() override{return ++refs;}
    ULONG STDMETHODCALLTYPE Release() override{auto n=--refs;if(!n)delete this;return n;}
    HRESULT STDMETHODCALLTYPE GetCount(DWORD* count) override{return inner->GetCount(count);}
    HRESULT STDMETHODCALLTYPE GetAt(DWORD index,PROPERTYKEY* key) override{return inner->GetAt(index,key);}
    HRESULT STDMETHODCALLTYPE GetValue(REFPROPERTYKEY key,PROPVARIANT* value) override {
        if(key.fmtid==advanced_key.fmtid&&key.pid==advanced_key.pid&&on_advanced_read)on_advanced_read();
        return inner->GetValue(key,value);
    }
    HRESULT STDMETHODCALLTYPE SetValue(REFPROPERTYKEY key,REFPROPVARIANT value) override {
        if(fail_set){fail_set=false;return HRESULT_FROM_WIN32(ERROR_WRITE_FAULT);}
        return inner->SetValue(key,value);
    }
    HRESULT STDMETHODCALLTYPE Commit() override {
        const auto hr=inner->Commit();
        if(hr==S_OK&&fail_commit){fail_commit=false;return HRESULT_FROM_WIN32(ERROR_WRITE_FAULT);}
        return hr;
    }
};
void test_ambiguous_write(std::u16string_view endpoint,const ljeq_settings_v1& settings){
    for(bool persisted:{false,true}){
        Microsoft::WRL::ComPtr<IPropertyStore> memory,fixture;
        check(PSCreateMemoryPropertyStore(IID_PPV_ARGS(memory.GetAddressOf()))==S_OK);
        auto* fault=new FaultStore(memory.Get());fixture.Attach(fault);
        ProfilePublisher writer(endpoint);
        check(writer.publish(fixture.Get(),48000,2,0,settings,settings)==S_OK&&writer.confirmed_revision()==1);
        auto changed=settings;changed.preamp_db=-6;
        fault->fail_set=!persisted;fault->fail_commit=persisted;
        check(writer.publish(fixture.Get(),48000,2,0,changed,changed)==HRESULT_FROM_WIN32(ERROR_WRITE_FAULT));
        check(writer.confirmed_revision()==1);
        wire::NativeProfile current{};
        check(read_profile_property(memory.Get(),endpoint,current)==S_OK&&current.sequence==(persisted?2u:1u));
        check(writer.publish(fixture.Get(),48000,2,0,changed,changed)==S_OK&&writer.confirmed_revision()==3);
        check(read_profile_property(memory.Get(),endpoint,current)==S_OK&&current.sequence==3&&current.first.preamp_db==-6);
        // An unrelated change after an ambiguous commit is not our retry.
        fault->fail_commit=true;changed.preamp_db=-9;
        check(writer.publish(fixture.Get(),48000,2,0,changed,changed)==HRESULT_FROM_WIN32(ERROR_WRITE_FAULT));
        check(read_profile_property(memory.Get(),endpoint,current)==S_OK&&current.sequence==4);
        current.first.preamp_db=-3;
        check(write_profile_property(memory.Get(),endpoint,current)==S_OK);
        check(writer.publish(fixture.Get(),48000,2,0,changed,changed)==HRESULT_FROM_WIN32(ERROR_REVISION_MISMATCH));
        check(writer.confirmed_revision()==3);
        check(read_profile_property(memory.Get(),endpoint,current)==S_OK&&current.sequence==4&&current.first.preamp_db==-3);
    }
}
void test_route_loss_during_write(std::u16string_view endpoint,const ljeq_settings_v1& settings){
    Microsoft::WRL::ComPtr<IPropertyStore> memory;
    check(PSCreateMemoryPropertyStore(IID_PPV_ARGS(memory.GetAddressOf()))==S_OK);
    ProfilePublisher writer(endpoint);
    check(writer.publish(memory.Get(),48000,2,0,settings,settings)==S_OK&&writer.confirmed_revision()==1);
    auto changed=settings;changed.preamp_db=-7;
    const auto disconnected=HRESULT_FROM_WIN32(ERROR_DEVICE_NOT_CONNECTED);
    unsigned calls=0;
    check(writer.publish_checked(memory.Get(),48000,2,0,changed,changed,[&]() noexcept {
        ++calls;return disconnected;
    })==disconnected&&calls==1&&writer.confirmed_revision()==1);
    wire::NativeProfile stored{};
    check(read_profile_property(memory.Get(),endpoint,stored)==S_OK&&stored.sequence==1);
    calls=0;
    check(writer.publish_checked(memory.Get(),48000,2,0,changed,changed,[&]() noexcept {
        return ++calls==1?S_OK:disconnected;
    })==disconnected&&calls==2&&writer.confirmed_revision()==1);
    check(read_profile_property(memory.Get(),endpoint,stored)==S_OK&&stored.sequence==2&&stored.first.preamp_db==-7);
    // Only a newly authorized session should resume after route loss.
    ProfilePublisher fresh(endpoint);
    check(fresh.publish(memory.Get(),48000,2,0,changed,changed)==S_OK&&fresh.confirmed_revision()==3);
}
void test_advanced_route_loss(std::u16string_view endpoint){
    Microsoft::WRL::ComPtr<IPropertyStore> memory;
    check(PSCreateMemoryPropertyStore(IID_PPV_ARGS(memory.GetAddressOf()))==S_OK);
    AdvancedProfile desired{},observed{};desired.peak_guard=true;
    const auto lost=HRESULT_FROM_WIN32(ERROR_DEVICE_NOT_CONNECTED);
    unsigned calls=0;
    check(publish_advanced_property_checked(memory.Get(),endpoint,48000,desired,[&]() noexcept {
        ++calls;return lost;
    })==lost&&calls==1);
    check(read_advanced_property(memory.Get(),endpoint,48000,observed)==S_FALSE);
    calls=0;
    check(publish_advanced_property_checked(memory.Get(),endpoint,48000,desired,[&]() noexcept {
        return ++calls==1?S_OK:lost;
    })==lost&&calls==2);
    // Persistence may already have occurred; do not overwrite it on failure.
    check(read_advanced_property(memory.Get(),endpoint,48000,observed)==S_OK&&observed.peak_guard);
    calls=0;
    check(publish_advanced_property_checked(memory.Get(),endpoint,48000,desired,[&]() noexcept {
        ++calls;return S_FALSE;
    })==E_UNEXPECTED&&calls==1);
    check(publish_advanced_property_checked(memory.Get(),endpoint,48000,desired,[&]() noexcept {
        return lost;
    })==lost);
    check(publish_advanced_property(memory.Get(),endpoint,48000,desired)==S_FALSE);
    desired.peak_guard=false;
    check(publish_advanced_property(memory.Get(),endpoint,48000,desired)==S_OK);
    check(read_advanced_property(memory.Get(),endpoint,48000,observed)==S_OK&&!observed.peak_guard);
}
void test_advanced_ownership_during_read(std::u16string_view endpoint,const ljeq_settings_v1& settings){
    Microsoft::WRL::ComPtr<IPropertyStore> memory,fixture;
    check(PSCreateMemoryPropertyStore(IID_PPV_ARGS(memory.GetAddressOf()))==S_OK);
    auto* fault=new FaultStore(memory.Get());fixture.Attach(fault);
    ProfilePublisher writer(endpoint);
    check(writer.publish(memory.Get(),48000,2,0,settings,settings)==S_OK);
    wire::NativeProfile saved{};
    check(read_profile_property(memory.Get(),endpoint,saved)==S_OK);
    auto changed=saved;changed.first.preamp_db=-5;
    const auto verify=[&]() noexcept {
        return verify_confirmed_profile(fixture.Get(),endpoint,48000,2,
            [&](const wire::NativeProfile& current) noexcept {return writer.matches_confirmed(current);});
    };
    AdvancedProfile desired{},observed{};desired.peak_guard=true;
    const auto conflict=HRESULT_FROM_WIN32(ERROR_REVISION_MISMATCH);
    check(verify()==S_OK);
    // Foreign static edit arrives during the first advanced read: do not
    // persist advanced settings against a different static snapshot.
    unsigned reads=0;
    fault->on_advanced_read=[&]{if(++reads==1)check(write_profile_property(memory.Get(),endpoint,changed)==S_OK);};
    check(publish_advanced_property_checked(fixture.Get(),endpoint,48000,desired,verify)==conflict);
    check(read_advanced_property(memory.Get(),endpoint,48000,observed)==S_FALSE);
    check(write_profile_property(memory.Get(),endpoint,saved)==S_OK);
    // A change during readback is ambiguous persistence, not confirmed
    // success and not permission to overwrite the newer static profile.
    reads=0;
    fault->on_advanced_read=[&]{if(++reads==2)check(write_profile_property(memory.Get(),endpoint,changed)==S_OK);};
    check(publish_advanced_property_checked(fixture.Get(),endpoint,48000,desired,verify)==conflict);
    fault->on_advanced_read={};
    check(read_advanced_property(memory.Get(),endpoint,48000,observed)==S_OK&&observed.peak_guard);
    wire::NativeProfile actual{};
    check(read_profile_property(memory.Get(),endpoint,actual)==S_OK&&actual.sequence==saved.sequence&&actual.first.preamp_db==-5);
    check(verify()==conflict);
}
int main(){
    // Pure command dispatch: listing can never be mistaken for lab admission.
    check(preflight_mode(1)==PreflightMode::inspect_default);
    check(preflight_mode(2,"--lab-ready")==PreflightMode::lab_ready);
    check(preflight_mode(3,"--lab-ready","--summary")==PreflightMode::setup_summary);
    check(preflight_mode(3,"--lab-ready","--unknown")==PreflightMode::invalid);
    check(preflight_mode(3,"--usb-state","--summary")==PreflightMode::invalid);
    check(preflight_mode(2,"--usb-state")==PreflightMode::usb_state);
    check(preflight_mode(3,"--usb-state")==PreflightMode::invalid);
    check(preflight_mode(2,"--list-render")==PreflightMode::list_render);
    check(preflight_mode(2,"--list-topology")==PreflightMode::list_topology);
    check(preflight_mode(3,"--list-topology")==PreflightMode::invalid);
    check(preflight_mode(2,"--install")==PreflightMode::invalid);
    check(preflight_mode(3,"--list-render")==PreflightMode::invalid);
    // Structured error details without leaking device identity or claiming
    // that skipped stages, stale reports or successful reads prove playback.
    NativePreflightReport review;
    review.endpoint=L"fixture";
    check(preflight_stage_summary(review,L"fixture").empty());
    review.protection=HRESULT_FROM_WIN32(ERROR_NOT_SUPPORTED);
    review.activation=HRESULT_FROM_WIN32(ERROR_NOT_FOUND);
    auto summary=preflight_stage_summary(review,L"fixture");
    check(summary.find(L"0x80070032")!=std::wstring::npos&&summary.find(L"0x80070490")!=std::wstring::npos);
    check(summary.find(L"Perfil")==std::wstring::npos&&summary.find(L"fixture")==std::wstring::npos);
    check(summary.find(L"Contexto CAPX")!=std::wstring::npos&&summary.find(L"Lectura CAPX")==std::wstring::npos);
    check(preflight_stage_summary(review,L"other").empty());
    review.code=5;check(preflight_stage_summary(review,L"fixture").empty());
    review.code=0;review.protection=S_OK;review.activation=S_OK;review.capx=S_OK;review.profile=S_FALSE;
    check(preflight_stage_summary(review,L"fixture").find(L"sin perfil")!=std::wstring::npos);
    // A scan and the render monitor can sample different shared formats
    // without an endpoint change. Both launch paths use this same decision.
    {
        using deployment::Decision;
        auto trial=review;
        trial.lab_candidate=true;trial.decision=Decision::candidate_only;
        trial.rate=48000;trial.channels=2;trial.native_seen=true;trial.guard=S_OK;
        const auto ready=[](const NativePreflightReport& r){return r.permits_trial(L"fixture",48000,2);};
        const auto reason=[](const NativePreflightReport& r,bool eligible=true){
            return std::wstring_view(trial_status(r,L"fixture",48000,2,eligible));
        };
        check(trial.eligible_for_edit_probe()&&!ready(trial));
        trial.edit=E_ACCESSDENIED;
        check(!ready(trial)&&reason(trial).find(L"editarlo")!=std::wstring_view::npos);
        check(preflight_stage_summary(trial,L"fixture").find(L"0x80070005")!=std::wstring::npos);
        trial.edit=S_FALSE;check(!ready(trial));
        trial.edit=S_OK;
        check(ready(trial)); // First use, no stored profile yet.
        check(setup_guidance(trial).empty());
        {
            // An OEM render output with existing external EQ entries, a
            // missing CAPX context and an unverified audio protection policy.
            auto oem=trial;
            oem.code=3;oem.lab_candidate=false;oem.decision=Decision::existing_effects;
            oem.native_seen=false;oem.external_seen=true;oem.system_effects=S_OK;
            oem.protection=HRESULT_FROM_WIN32(ERROR_NOT_SUPPORTED);
            oem.activation=HRESULT_FROM_WIN32(ERROR_NOT_FOUND);
            oem.capx=oem.profile=oem.guard=oem.edit=E_PENDING;
            const auto guidance=setup_guidance(oem);
            check(!ready(oem)&&oem.usb_stage()==UsbStage::blocked);
            check(reason(oem).find(L"Equalizer APO")!=std::wstring_view::npos);
            for(auto text:{L"no figura",L"fabricante",L"CAPX",L"audio protegido"})
                check(guidance.find(text)!=std::wstring::npos);
            check(guidance.find(L"USB")==std::wstring::npos);
            oem.activation=E_ACCESSDENIED;
            check(setup_guidance(oem).find(L"Falta el contexto")==std::wstring::npos);
            check(setup_guidance(oem).find(L"denegó")!=std::wstring::npos);
            oem.code=5;
            check(setup_guidance(oem).find(L"Equalizer APO")==std::wstring::npos);
        }
        {
            auto usb=trial;
            check(usb.usb_stage()==UsbStage::blocked);
            usb.usb_speaker=true;usb.system_effects=S_OK;usb.stream_eq={true,1,1};
            check(usb.usb_stage()==UsbStage::isolated);
            usb.stream_eq.count=2;check(usb.usb_stage()==UsbStage::blocked);
            usb.stream_eq={true,1,0};check(usb.usb_stage()==UsbStage::blocked);
            usb.stream_eq={true,0,0};check(usb.usb_stage()==UsbStage::blocked);
            usb.native_seen=false;usb.decision=Decision::unprovisioned;usb.lab_candidate=false;
            check(usb.usb_stage()==UsbStage::unused);
            usb.profile=S_OK;check(usb.usb_stage()==UsbStage::blocked);
            usb.code=3;usb.profile=E_PENDING;usb.capx=E_PENDING;
            usb.activation=E_ACCESSDENIED;check(usb.usb_stage()==UsbStage::blocked);
            usb.activation=HRESULT_FROM_WIN32(ERROR_NOT_FOUND);check(usb.usb_stage()==UsbStage::unused);
            check(setup_guidance(usb).find(L"README.md")!=std::wstring::npos);
            for(auto field:{&NativePreflightReport::protection,&NativePreflightReport::system_effects}){
                auto test=usb;test.*field=E_FAIL;check(test.usb_stage()==UsbStage::blocked);
                check(setup_guidance(test).find(L"README.md")==std::wstring::npos);
            }
            usb.external_seen=true;check(usb.usb_stage()==UsbStage::blocked);usb.external_seen=false;
            usb.usb_speaker=false;check(usb.usb_stage()==UsbStage::blocked);usb.usb_speaker=true;
            usb.stream_eq.available=false;check(usb.usb_stage()==UsbStage::blocked);
            usb.stream_eq={true,1,1};check(usb.usb_stage()==UsbStage::blocked);
            usb.stream_eq={true,0,0};usb.code=5;check(usb.usb_stage()==UsbStage::blocked);
        }
        check(!trial.permits_trial(L"other",48000,2)&&!trial.permits_trial(L"",48000,2));
        check(!trial.permits_trial(L"fixture",96000,2)&&!trial.permits_trial(L"fixture",48000,1));
        check(reason(trial).starts_with(L"Salida apta")&&!reason(trial,false).starts_with(L"Salida apta"));
        trial.profile=S_OK;check(ready(trial));
        for(int code:{1,2,3,4,5,6}){
            auto blocked=trial;blocked.code=code;check(!ready(blocked));
            check(!reason(blocked).starts_with(L"Salida apta"));
        }
        for(auto field:{&NativePreflightReport::protection,&NativePreflightReport::activation,&NativePreflightReport::capx,
                        &NativePreflightReport::profile,&NativePreflightReport::guard}){
            auto blocked=trial;blocked.*field=E_PENDING;check(!ready(blocked)&&!blocked.eligible_for_edit_probe());
            blocked.*field=E_ACCESSDENIED;check(!ready(blocked)&&!blocked.eligible_for_edit_probe());
        }
        auto blocked=trial;blocked.lab_candidate=false;check(!ready(blocked));
        blocked=trial;blocked.rate=8000;check(!blocked.permits_trial(L"fixture",8000,2));
        blocked=trial;blocked.decision=Decision::existing_effects;check(!ready(blocked));
        blocked.external_seen=true;blocked.native_seen=false;
        check(reason(blocked).find(L"Equalizer APO")!=std::wstring_view::npos);
        blocked.native_seen=true;
        check(reason(blocked).find(L"doble procesamiento")!=std::wstring_view::npos);
        blocked=trial;blocked.code=3;blocked.decision=Decision::unprovisioned;
        check(!blocked.eligible_for_edit_probe());
        blocked.activation=HRESULT_FROM_WIN32(ERROR_NOT_FOUND);blocked.capx=E_PENDING;
        check(reason(blocked).find(L"Falta el contexto")!=std::wstring_view::npos);
        blocked.activation=E_ACCESSDENIED;
        check(reason(blocked).find(L"activación")!=std::wstring_view::npos);
        blocked.activation=S_OK;blocked.capx=HRESULT_FROM_WIN32(ERROR_NOT_FOUND);
        check(reason(blocked).find(L"almacén de usuario")!=std::wstring_view::npos);
        blocked.capx=E_ACCESSDENIED;check(reason(blocked).find(L"denegó")!=std::wstring_view::npos);
        blocked=trial;blocked.code=4;blocked.profile=E_ACCESSDENIED;
        check(!ready(blocked)&&reason(blocked).find(L"curva guardada")!=std::wstring_view::npos);
        blocked.code=5;check(reason(blocked).find(L"CAPX")==std::wstring_view::npos);
    }
    // Pure policy fixtures: no registry reads or changes in CI.
    check(protected_audio_policy_result(ERROR_FILE_NOT_FOUND,0,0)==S_OK);
    check(protected_audio_policy_result(ERROR_SUCCESS,sizeof(DWORD),0)==S_OK);
    check(protected_audio_policy_result(ERROR_SUCCESS,sizeof(DWORD),1)==HRESULT_FROM_WIN32(ERROR_NOT_SUPPORTED));
    check(protected_audio_policy_result(ERROR_SUCCESS,sizeof(DWORD),2)==HRESULT_FROM_WIN32(ERROR_NOT_SUPPORTED));
    check(protected_audio_policy_result(ERROR_SUCCESS,1,0)==HRESULT_FROM_WIN32(ERROR_INVALID_DATA));
    check(protected_audio_policy_result(ERROR_ACCESS_DENIED,0,0)==HRESULT_FROM_WIN32(ERROR_ACCESS_DENIED));
    // Synthetic symbolic links: exact, case-insensitive, one enabled-list
    // entry, never a suffix/friendly name match or malformed MULTI_SZ.
    constexpr wchar_t links[]=L"DeviceA\\RearLineOutTopoSST\0DeviceA\\RearLineOutTopoSST3\0";
    constexpr wchar_t duplicate[]=L"DeviceA\\RearLineOutTopoSST\0devicea\\rearlineouttoposst\0";
    constexpr wchar_t malformed[]={L'A',L'\0'};
    check(unique_interface_link(links,L"devicea\\rearlineouttoposst"));
    check(unique_interface_link(links,L"DeviceA\\RearLineOutTopoSST3"));
    check(!unique_interface_link(links,L"RearLineOutTopoSST"));
    check(!unique_interface_link(links,L"DeviceB\\RearLineOutTopoSST"));
    check(!unique_interface_link(links,L"DeviceA\\RearLineOutTopo"));
    check(!unique_interface_link(duplicate,L"DeviceA\\RearLineOutTopoSST"));
    check(!unique_interface_link(malformed,L"A"));
    check(!unique_interface_link(links,L""));

    check(SUCCEEDED(CoInitializeEx(nullptr,COINIT_MULTITHREADED)));
    struct Apartment {~Apartment(){CoUninitialize();}} apartment;
    Microsoft::WRL::ComPtr<IPropertyStore> store;
    check(SUCCEEDED(PSCreateMemoryPropertyStore(IID_PPV_ARGS(store.GetAddressOf()))));
    constexpr std::u16string_view endpoint=u"{0.0.0.00000000}.{99887766-5544-3322-1100-AABBCCDDEEFF}";
    wire::NativeProfile m{},out{};m.sequence=9;
    check(ljeq_defaults(&m.first,sizeof(m.first))==LJEQ_OK);m.second=m.first;
    check(read_profile_property(store.Get(),endpoint,out)==S_FALSE);
    m.first.bands[3].hz=m.second.bands[3].hz=1000;
    m.first.bands[3].gain_db=-9;m.second.bands[3].gain_db=6;m.domain=LJEQ_EQ_LR;
    check(write_profile_property(store.Get(),endpoint,m)==S_OK&&read_profile_property(store.Get(),endpoint,out)==S_OK);
    check(out.sequence==9&&out.domain==LJEQ_EQ_LR&&out.first.bands[3].gain_db==-9&&out.second.bands[3].gain_db==6);
    check(read_profile_property(store.Get(),u"another device",out)==E_INVALIDARG&&out.sequence==9);
    wire::NativeProfile startup{};
    check(startup_profile(store.Get(),endpoint,48000,2,startup)==S_OK&&startup.sequence==9);
    check(startup_profile(store.Get(),endpoint,48000,1,startup)==E_INVALIDARG&&startup.sequence==9);
    DirectEffect effect;check(effect.lock_split(48000,480,startup.domain,startup.first,startup.second)==LJEQ_OK);
    float x[960]{},y[960]{};
    for(unsigned i=0;i<480;++i)x[2*i]=x[2*i+1]=float(.1*std::sin(2*std::numbers::pi*i/48.));
    for(unsigned i=0;i<60;++i)check(effect.process(x,y,480).status==LJEQ_OK);
    double in=0,l=0,r=0;for(unsigned i=0;i<480;++i){in+=double(x[2*i])*x[2*i];l+=double(y[2*i])*y[2*i];r+=double(y[2*i+1])*y[2*i+1];}
    check(std::abs(10*std::log10(l/in)+9)<.02&&std::abs(10*std::log10(r/in)-6)<.02);
    // A replacement is read on a new lock; a bad value cannot overwrite it.
    m.sequence=10;m.first.bands[3].gain_db=-6;m.second.bands[3].gain_db=3;
    check(write_profile_property(store.Get(),endpoint,m)==S_OK);
    check(startup_profile(store.Get(),endpoint,96000,2,startup)==S_OK&&startup.sequence==10&&startup.first.bands[3].gain_db==-6&&startup.second.bands[3].gain_db==3);
    uint64_t accepted=9;unsigned submitted=0;
    auto submit=[&](const wire::NativeProfile& next){++submitted;return effect.submit_split(next.domain,next.first,next.second,next.sequence);};
    check(refresh_profile(store.Get(),endpoint,48000,2,accepted,[](const auto&){return LJEQ_BUSY;})==HRESULT_FROM_WIN32(ERROR_BUSY)&&accepted==9);
    check(refresh_profile(store.Get(),endpoint,48000,2,accepted,submit)==S_OK&&accepted==10&&submitted==1);
    check(refresh_profile(store.Get(),endpoint,48000,2,accepted,submit)==S_FALSE&&submitted==1);
    for(unsigned i=0;i<60;++i)check(effect.process(x,y,480).status==LJEQ_OK);
    l=r=0;for(unsigned i=0;i<480;++i){l+=double(y[2*i])*y[2*i];r+=double(y[2*i+1])*y[2*i+1];}
    uint64_t revision=0;check(effect.processed_revision(revision)==LJEQ_OK&&revision==10);
    check(std::abs(10*std::log10(l/in)+6)<.02&&std::abs(10*std::log10(r/in)-3)<.02);
    check(!profile_notification(nullptr));
    APO_NOTIFICATION notification{};check(!profile_notification(&notification));
    PropertyValue corrupt;check(SUCCEEDED(InitPropVariantFromString(L"not a profile",&corrupt.value)));
    check(SUCCEEDED(store->SetValue(profile_key,corrupt.value))&&SUCCEEDED(store->Commit()));
    check(read_profile_property(store.Get(),endpoint,out)==E_INVALIDARG&&out.sequence==9);
    check(startup_profile(store.Get(),endpoint,48000,2,startup)==E_INVALIDARG&&startup.sequence==10);
    check(refresh_profile(store.Get(),endpoint,48000,2,accepted,submit)==E_INVALIDARG&&accepted==10&&submitted==1);
    ProfilePublisher damaged(endpoint);
    check(damaged.publish(store.Get(),48000,2,m.domain,m.first,m.second)==E_INVALIDARG&&damaged.confirmed_revision()==0);
    // Restore fixture explicitly (publisher must not repair a corrupt property).
    check(write_profile_property(store.Get(),endpoint,m)==S_OK);
    ProfilePublisher publisher(endpoint);
    check(publisher.publish(store.Get(),48000,1,m.domain,m.first,m.second)==E_INVALIDARG);
    check(publisher.publish(store.Get(),48000,2,m.domain,m.first,m.second)==S_OK&&publisher.confirmed_revision()==11);
    ProfilePublisher restarted(endpoint);
    auto next=m.first;next.bands[3].gain_db=-12;
    check(restarted.publish(store.Get(),48000,2,0,next,next)==S_OK&&restarted.confirmed_revision()==12);
    ProfilePublisher foreign(u"another endpoint");
    check(foreign.publish(store.Get(),48000,2,0,next,next)==E_INVALIDARG);
    check(read_profile_property(store.Get(),endpoint,out)==S_OK&&out.sequence==12&&out.domain==0);
    check(refresh_profile(store.Get(),endpoint,48000,2,accepted,[&](const auto& p){return effect.submit(p.first,p.sequence);})==S_OK&&accepted==12);
    for(unsigned i=0;i<60;++i)check(effect.process(x,y,480).status==LJEQ_OK);
    l=r=0;for(unsigned i=0;i<480;++i){l+=double(y[2*i])*y[2*i];r+=double(y[2*i+1])*y[2*i+1];}
    check(effect.processed_revision(revision)==LJEQ_OK&&revision==12);
    check(std::abs(10*std::log10(l/in)+12)<.02&&std::abs(10*std::log10(r/in)+12)<.02);
    // Detect a static change during the advanced transaction, without
    // trying to undo that change or reporting the transaction as confirmed.
    wire::NativeProfile saved{};
    check(read_profile_property(store.Get(),endpoint,saved)==S_OK&&saved.sequence==12);
    unsigned actions=0;
    const auto matches=[&](const wire::NativeProfile& current) noexcept {return restarted.matches_confirmed(current);};
    check(with_confirmed_profile(store.Get(),endpoint,48000,2,matches,[&]() noexcept {
        ++actions;return S_FALSE;
    })==S_FALSE&&actions==1);
    auto changed=saved;changed.first.preamp_db=-4;
    check(with_confirmed_profile(store.Get(),endpoint,48000,2,matches,[&]() noexcept {
        ++actions;return write_profile_property(store.Get(),endpoint,changed);
    })==HRESULT_FROM_WIN32(ERROR_REVISION_MISMATCH)&&actions==2);
    check(with_confirmed_profile(store.Get(),endpoint,48000,2,matches,[&]() noexcept {
        ++actions;return S_OK;
    })==HRESULT_FROM_WIN32(ERROR_REVISION_MISMATCH)&&actions==2);
    wire::NativeProfile observed{};
    check(read_profile_property(store.Get(),endpoint,observed)==S_OK&&observed.sequence==12&&observed.first.preamp_db==-4);
    check(write_profile_property(store.Get(),endpoint,saved)==S_OK);
    // An older writer must not overwrite the newer writer's confirmed
    // snapshot, even when the persisted revision increased normally.
    check(publisher.publish(store.Get(),48000,2,0,next,next)==HRESULT_FROM_WIN32(ERROR_REVISION_MISMATCH));
    check(publisher.confirmed_revision()==11);
    check(read_profile_property(store.Get(),endpoint,out)==S_OK&&out.sequence==12);
    auto altered=out;altered.first.bands[3].gain_db=-3;
    check(write_profile_property(store.Get(),endpoint,altered)==S_OK);
    check(restarted.publish(store.Get(),48000,2,0,next,next)==HRESULT_FROM_WIN32(ERROR_REVISION_MISMATCH));
    check(read_profile_property(store.Get(),endpoint,out)==S_OK&&out.sequence==12&&out.first.bands[3].gain_db==-3);
    // A new writer generation can explicitly start from the changed value.
    ProfilePublisher reauthorized(endpoint);
    check(reauthorized.publish(store.Get(),48000,2,0,next,next)==S_OK&&reauthorized.confirmed_revision()==13);
    // A store rollback/reset during an existing writer generation must
    // not be overwritten, even when its contents are otherwise valid.
    check(write_profile_property(store.Get(),endpoint,m)==S_OK);
    check(restarted.publish(store.Get(),48000,2,0,next,next)==HRESULT_FROM_WIN32(ERROR_REVISION_MISMATCH));
    check(restarted.confirmed_revision()==12);
    check(read_profile_property(store.Get(),endpoint,out)==S_OK&&out.sequence==m.sequence);
    Microsoft::WRL::ComPtr<IPropertyStore> empty_store;
    check(PSCreateMemoryPropertyStore(IID_PPV_ARGS(empty_store.GetAddressOf()))==S_OK);
    check(read_profile_property(empty_store.Get(),endpoint,out)==S_FALSE);
    check(restarted.publish(empty_store.Get(),48000,2,0,next,next)==HRESULT_FROM_WIN32(ERROR_REVISION_MISMATCH));
    check(restarted.confirmed_revision()==12);
    check(read_profile_property(empty_store.Get(),endpoint,out)==S_FALSE);
    // A foreign writer can change just one dynamic slot without incrementing
    // the revision. Reject the next local edit and preserve the foreign bytes.
    ProfilePublisher combined(endpoint);
    wire::NativeBands live_bands{};
    live_bands[15]={sizeof(ljeq_dynamic_band_v1),1,1000,1,-60,-9,5,100};
    const auto publish_live=[&](){
        return combined.publish_checked(empty_store.Get(),48000,2,0,next,next,
            []() noexcept {return S_OK;},live_bands);
    };
    check(publish_live()==S_OK&&combined.confirmed_revision()==1);
    check(read_profile_property(empty_store.Get(),endpoint,out)==S_OK&&out.dynamic&&
          out.dynamic->at(15).range_db==-9&&combined.matches_confirmed(out));
    out.dynamic->at(15).range_db=-5;
    check(write_profile_property(empty_store.Get(),endpoint,out)==S_OK&&!combined.matches_confirmed(out));
    check(publish_live()==HRESULT_FROM_WIN32(ERROR_REVISION_MISMATCH)&&combined.confirmed_revision()==1);
    check(read_profile_property(empty_store.Get(),endpoint,out)==S_OK&&out.sequence==1&&
          out.dynamic&&out.dynamic->at(15).range_db==-5);
    test_ambiguous_write(endpoint,next);
    test_route_loss_during_write(endpoint,next);
    test_advanced_route_loss(endpoint);
    test_advanced_ownership_during_read(endpoint,next);
    check(open_user_profile_store(nullptr,STGM_READ,store.ReleaseAndGetAddressOf())==E_INVALIDARG);
    std::cout<<"OK: bounded property roundtrip, wrong endpoint, malformed value and split PCM response\n";
}
