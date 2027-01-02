#pragma once
// Windows 11 CAPX settings bridge. All operations are non-real-time.
// No direct registry access, new worker thread, registration or elevation.
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include <audioengineextensionapo.h>
#include <mmdeviceapi.h>
#include <propsys.h>
#include <propvarutil.h>
#include <wrl/client.h>
#include <ljeq/native_preview.hpp>
#include <ljeq/editor_model.hpp>
namespace ljeq::windows {
inline constexpr GUID profile_context={0x8d633d62,0x6d09,0x4f5e,{0x95,0x7a,0x5e,0x8c,0x4f,0xab,0x70,0x31}};
inline constexpr PROPERTYKEY profile_key={profile_context,2};
inline constexpr PROPERTYKEY preview_key={profile_context,4};
inline constexpr std::size_t property_chars=2*wire::native_max;
// COM success codes other than S_OK are not completion of a required operation.
inline HRESULT require_complete(HRESULT hr) noexcept {return hr==S_OK?S_OK:FAILED(hr)?hr:E_UNEXPECTED;}
struct PropertyValue {
    PROPVARIANT value{};
    PropertyValue(){PropVariantInit(&value);}
    ~PropertyValue(){PropVariantClear(&value);}
    PropertyValue(const PropertyValue&)=delete;
    PropertyValue& operator=(const PropertyValue&)=delete;
};
// OS mediates permissions to the user FX store identified by this context.
// Missing provisioned context or access denied is a failure, never a reason
// to write to private registry keys or to weaken the endpoint ACL.
inline HRESULT open_user_profile_store(IMMDevice* endpoint,DWORD access,IPropertyStore** out,
                                       HRESULT* activation=nullptr,bool temporary=false) noexcept {
    if(activation)*activation=E_PENDING;
    if(!out)return E_POINTER;*out=nullptr;
    if(!endpoint||(access!=STGM_READ&&access!=STGM_READWRITE))return E_INVALIDARG;
    PropertyValue param;
    auto hr=InitPropVariantFromCLSID(profile_context,&param.value);if(hr!=S_OK)return require_complete(hr);
    Microsoft::WRL::ComPtr<IAudioSystemEffectsPropertyStore> store;
    hr=endpoint->Activate(__uuidof(IAudioSystemEffectsPropertyStore),CLSCTX_INPROC_SERVER,&param.value,reinterpret_cast<void**>(store.GetAddressOf()));
    hr=hr==S_OK&&!store?E_UNEXPECTED:require_complete(hr);
    if(activation)*activation=hr;
    if(hr!=S_OK)return hr;
    Microsoft::WRL::ComPtr<IPropertyStore> user;
    hr=temporary?store->OpenVolatilePropertyStore(access,user.GetAddressOf()):
        store->OpenUserPropertyStore(access,user.GetAddressOf());
    if(hr!=S_OK||!user)return hr==S_OK?E_UNEXPECTED:require_complete(hr);
    *out=user.Detach();return S_OK;
}
// Check the same access mode as the publisher without exposing the handle,
// taking the writer lease, creating a profile, calling SetValue or committing.
inline HRESULT probe_profile_edit_access(IMMDevice* endpoint) noexcept {
    Microsoft::WRL::ComPtr<IPropertyStore> probe;
    return open_user_profile_store(endpoint,STGM_READWRITE,probe.GetAddressOf());
}
// A single bounded text property carries the whole versioned snapshot.
// Endpoint identity and CRC are rechecked by the receiver. This is not
// cryptographic authentication; trust comes from Windows' store permissions.
inline HRESULT write_packet(IPropertyStore* store,REFPROPERTYKEY key,const wire::NativeBytes& packet,std::size_t size) noexcept {
    if(!store)return E_POINTER;
    if(!size||size>packet.size())return E_INVALIDARG;
    std::array<wchar_t,property_chars+1> chars{};constexpr wchar_t hex[]=L"0123456789abcdef";
    for(std::size_t i=0;i<size;++i){chars[2*i]=hex[packet[i]>>4];chars[2*i+1]=hex[packet[i]&15];}
    PropertyValue value;auto hr=InitPropVariantFromString(chars.data(),&value.value);
    if(hr!=S_OK)return require_complete(hr);
    hr=store->SetValue(key,value.value);
    if(hr!=S_OK)return require_complete(hr);
    return require_complete(store->Commit());
}
inline HRESULT write_profile_property(IPropertyStore* store,std::u16string_view endpoint,const wire::NativeProfile& m) noexcept {
    wire::NativeBytes packet{};
    const auto size=wire::encode_native(endpoint,m,packet);
    return write_packet(store,profile_key,packet,size);
}
inline HRESULT write_preview_property(IPropertyStore* store,std::u16string_view endpoint,const wire::PreviewRequest& m) noexcept {
    if(!m.valid_at(GetTickCount64()))return HRESULT_FROM_WIN32(ERROR_TIMEOUT);
    wire::NativeBytes packet{};
    const auto size=wire::encode_preview(endpoint,m,packet);
    return write_packet(store,preview_key,packet,size);
}
template<class Decode>
inline HRESULT read_packet(IPropertyStore* store,REFPROPERTYKEY key,Decode decode) noexcept {
    if(!store)return E_POINTER;
    PropertyValue value;auto hr=store->GetValue(key,&value.value);if(hr!=S_OK)return require_complete(hr);
    if(value.value.vt==VT_EMPTY)return S_FALSE;
    if(value.value.vt!=VT_LPWSTR||!value.value.pwszVal)return E_INVALIDARG;
    const auto* chars=value.value.pwszVal;
    std::size_t n=0;while(n<=property_chars&&chars[n])++n;
    if(!n||n>property_chars||n%2)return E_INVALIDARG;
    auto hex=[](wchar_t c)->int{return c>=L'0'&&c<=L'9'?c-L'0':c>=L'a'&&c<=L'f'?c-L'a'+10:-1;};
    wire::NativeBytes packet{};
    for(std::size_t i=0;i<n/2;++i){const int a=hex(chars[2*i]),b=hex(chars[2*i+1]);if(a<0||b<0)return E_INVALIDARG;packet[i]=static_cast<uint8_t>((a<<4)|b);}
    return decode(std::span(packet).first(n/2))?S_OK:E_INVALIDARG;
}
inline HRESULT read_profile_property(IPropertyStore* store,std::u16string_view endpoint,wire::NativeProfile& out) noexcept {
    return read_packet(store,profile_key,[&](auto data){return wire::decode_native(data,endpoint,out);});
}
inline HRESULT read_preview_property(IPropertyStore* store,std::u16string_view endpoint,wire::PreviewRequest& out) noexcept {
    return read_packet(store,preview_key,[&](auto data){return wire::decode_preview(data,endpoint,GetTickCount64(),out);});
}
// Non-RT publisher, scoped to one endpoint and one exclusively owned writer.
// Read the persisted revision before each commit so reopening the editor does
// not restart its sequence. Reserve attempted revisions even on ambiguous
// Commit failures. Do not overwrite damaged or foreign properties. This is
// not an interprocess compare-and-swap; caller must enforce a single writer.
class ProfilePublisher {
    std::array<char16_t,wire::endpoint_limit> id{};
    std::size_t length=0;
    uint64_t attempted=0,confirmed=0;
    // Remember the exact last observed snapshot and our most recent write
    // attempt. An ambiguous commit may have persisted either one.
    wire::NativeBytes baseline{},last_write{};
    std::size_t baseline_size=0,last_write_size=0;
    bool baseline_known=false;
public:
    explicit ProfilePublisher(std::u16string_view endpoint) noexcept {
        if(wire::valid_endpoint(endpoint)){length=endpoint.size();std::copy(endpoint.begin(),endpoint.end(),id.begin());}
    }
    uint64_t confirmed_revision()const noexcept{return confirmed;}
    // A revision number alone is not proof of ownership: another writer
    // can replace the profile with different bytes at the same revision.
    bool matches_confirmed(const wire::NativeProfile& current) const noexcept {
        if(!confirmed||current.sequence!=confirmed||!baseline_known||!baseline_size)return false;
        wire::NativeBytes actual{};
        const auto n=wire::encode_native({id.data(),length},current,actual);
        return n==baseline_size&&std::equal(actual.begin(),actual.begin()+n,baseline.begin());
    }
    HRESULT publish(IPropertyStore* store,unsigned rate,unsigned channels,uint32_t domain,
                    const ljeq_settings_v1& first,const ljeq_settings_v1& second) noexcept {
        return publish_checked(store,rate,channels,domain,first,second,[]() noexcept {return S_OK;});
    }
    template<class Verify>
    HRESULT publish_checked(IPropertyStore* store,unsigned rate,unsigned channels,uint32_t domain,
                            const ljeq_settings_v1& first,const ljeq_settings_v1& second,Verify&& verify,
                            const std::optional<wire::NativeBands>& dynamic={},RoomMix room={},bool bypass_effects=false) noexcept {
        if(!store||!length||(room!=RoomMix{}&&channels!=2))return E_INVALIDARG;
        const std::u16string_view endpoint{id.data(),length};
        Prepared a{},b{};
        if((channels!=1&&channels!=2)||(domain&&channels!=2)||
           !EditorModel::coefficients(first,rate,a)||(domain&&!EditorModel::coefficients(second,rate,b)))return E_INVALIDARG;
        wire::NativeProfile previous{};
        auto hr=read_profile_property(store,endpoint,previous);
        if(hr!=S_OK&&hr!=S_FALSE)return hr;
        // A previously confirmed revision must not disappear or move
        // backwards during this writer generation. Treat such a store reset
        // as lost authorization, not permission to silently recreate it.
        if(confirmed&&(hr==S_FALSE||previous.sequence<confirmed))
            return HRESULT_FROM_WIN32(ERROR_REVISION_MISMATCH);
        wire::NativeBytes observed{};
        const auto observed_size=hr==S_OK?wire::encode_native(endpoint,previous,observed):0;
        if(hr==S_OK&&!observed_size)return E_INVALIDARG;
        const auto matches=[&](const wire::NativeBytes& bytes,std::size_t size) noexcept {
            return size==observed_size&&std::equal(observed.begin(),observed.begin()+observed_size,bytes.begin());
        };
        if(baseline_known&&!matches(baseline,baseline_size)&&
           !(last_write_size&&matches(last_write,last_write_size)))
            return HRESULT_FROM_WIN32(ERROR_REVISION_MISMATCH);
        const auto floor=std::max<uint64_t>(attempted,hr==S_OK?previous.sequence:0);
        if(floor==std::numeric_limits<uint64_t>::max())return HRESULT_FROM_WIN32(ERROR_ARITHMETIC_OVERFLOW);
        const wire::NativeProfile candidate{floor+1,domain,first,second,dynamic,room,bypass_effects};
        wire::NativeBytes expected{},actual{};
        const auto n=wire::encode_native(endpoint,candidate,expected);
        if(!n)return E_INVALIDARG;
        // A device may disappear while reading the previous profile.
        // Reject before reserving a revision or touching the store.
        hr=require_complete(verify());if(hr!=S_OK)return hr;
        baseline=observed;baseline_size=observed_size;baseline_known=true;
        last_write=expected;last_write_size=n;
        attempted=candidate.sequence;
        hr=write_profile_property(store,endpoint,candidate);if(hr!=S_OK)return FAILED(hr)?hr:E_FAIL;
        wire::NativeProfile readback{};
        hr=read_profile_property(store,endpoint,readback);if(hr!=S_OK)return FAILED(hr)?hr:E_FAIL;
        const auto m=wire::encode_native(endpoint,readback,actual);
        if(n!=m||!std::equal(expected.begin(),expected.begin()+n,actual.begin()))return HRESULT_FROM_WIN32(ERROR_WRITE_FAULT);
        // The write may have persisted even if the endpoint is gone.
        // Retain attempted evidence but do not confirm a lost route.
        hr=require_complete(verify());if(hr!=S_OK)return hr;
        baseline=expected;baseline_size=n;
        confirmed=candidate.sequence;return S_OK;
    }
};
// Cooperative machine-wide lease for LJ-EQ writers. Conservative: only
// one authorized native editor writer at a time, even across endpoints.
// The named object's existence is the lease; no thread-owned mutex,
// recursive acquisition, blocking wait, or privileged ACL change.
// Foreign processes can deny availability, not gain CAPX write permission.
class NativeWriterLease {
    HANDLE handle=nullptr;
public:
    NativeWriterLease()=default;
    ~NativeWriterLease(){release();}
    NativeWriterLease(const NativeWriterLease&)=delete;
    NativeWriterLease& operator=(const NativeWriterLease&)=delete;
    HRESULT acquire() noexcept {
        if(handle)return S_OK;
        SetLastError(ERROR_SUCCESS);
        HANDLE candidate=CreateMutexExW(nullptr,L"Global\\LJ-EQ-CAPX-Writer-v1",0,SYNCHRONIZE);
        const DWORD error=GetLastError();
        if(!candidate)return HRESULT_FROM_WIN32(error?error:ERROR_GEN_FAILURE);
        if(error==ERROR_ALREADY_EXISTS){CloseHandle(candidate);return HRESULT_FROM_WIN32(ERROR_BUSY);}
        handle=candidate;return S_OK;
    }
    void release() noexcept {if(handle){CloseHandle(handle);handle=nullptr;}}
};
// Reconfirm exact endpoint identity, active state and render direction.
// Only call on non-realtime CAPX control/startup paths.
inline HRESULT verify_startup_endpoint(IMMDevice* endpoint,std::wstring_view id) noexcept {
    if(!endpoint||id.empty()||id.size()>wire::endpoint_limit)return E_INVALIDARG;
    LPWSTR raw=nullptr;const auto hr=endpoint->GetId(&raw);
    struct FreeId{LPWSTR p;~FreeId(){CoTaskMemFree(p);}} owner{raw};
    if(hr!=S_OK||!raw)return hr==S_OK?E_UNEXPECTED:require_complete(hr);
    if(id!=raw)return E_INVALIDARG;
    DWORD state=0;auto status=endpoint->GetState(&state);
    if(status!=S_OK)return require_complete(status);
    if(state!=DEVICE_STATE_ACTIVE)return HRESULT_FROM_WIN32(ERROR_DEVICE_NOT_CONNECTED);
    Microsoft::WRL::ComPtr<IMMEndpoint> direction;
    status=endpoint->QueryInterface(IID_PPV_ARGS(direction.GetAddressOf()));
    if(status!=S_OK||!direction)return status==S_OK?E_UNEXPECTED:require_complete(status);
    EDataFlow flow=eAll;status=direction->GetDataFlow(&flow);
    if(status!=S_OK)return require_complete(status);
    return flow==eRender?S_OK:E_INVALIDARG;
}
// Endpoint-bound editor-side client. The caller must complete deployment
// authorization before using it. The lease only coordinates LJ-EQ clients;
// OS permissions still govern access and other writers are not controlled.
// This does not register or activate any effect. No fallback to registry writes.
class EndpointProfilePublisher {
    std::wstring expected;
    ProfilePublisher publisher;
    NativeWriterLease lease;
    static std::u16string key(std::wstring_view value){
        if(value.empty()||value.size()>wire::endpoint_limit)return {};
        static_assert(sizeof(wchar_t)==sizeof(char16_t));
        return std::u16string(value.begin(),value.end());
    }
public:
    explicit EndpointProfilePublisher(std::wstring_view endpoint):
        expected(endpoint.size()<=wire::endpoint_limit?endpoint:std::wstring_view{}),publisher(key(expected)){}
    EndpointProfilePublisher(const EndpointProfilePublisher&)=delete;
    EndpointProfilePublisher& operator=(const EndpointProfilePublisher&)=delete;
    uint64_t confirmed_revision()const noexcept{return publisher.confirmed_revision();}
    bool matches_confirmed(const wire::NativeProfile& current)const noexcept{return publisher.matches_confirmed(current);}
    void release_writer()noexcept{lease.release();}
    HRESULT verify_endpoint(IMMDevice* endpoint)const noexcept{return verify_startup_endpoint(endpoint,expected);}
    // Share the same endpoint validation and cooperative lease across all
    // CAPX writes. Call only on the single-owner non-RT control thread.
    // The callback is synchronous and must not retain the property store.
    template<class Action>
    HRESULT with_user_store(IMMDevice* endpoint,Action&& action) noexcept {
        auto hr=verify_startup_endpoint(endpoint,expected);
        if(hr!=S_OK){lease.release();return hr;}
        hr=lease.acquire();if(hr!=S_OK)return hr;
        Microsoft::WRL::ComPtr<IPropertyStore> store;
        hr=open_user_profile_store(endpoint,STGM_READWRITE,store.GetAddressOf());
        if(hr!=S_OK||!store){lease.release();return hr==S_OK?E_UNEXPECTED:require_complete(hr);}
        // Opening CAPX may block while the device changes state. Do not
        // enter the write callback using only the earlier validation.
        hr=verify_startup_endpoint(endpoint,expected);
        if(hr!=S_OK){lease.release();return hr;}
        std::array<char16_t,wire::endpoint_limit> id{};
        for(std::size_t i=0;i<expected.size();++i)id[i]=static_cast<char16_t>(expected[i]);
        return action(store.Get(),std::u16string_view(id.data(),expected.size()));
    }
    HRESULT publish(IMMDevice* endpoint,unsigned rate,unsigned channels,uint32_t domain,
                    const ljeq_settings_v1& first,const ljeq_settings_v1& second,
                    const std::optional<wire::NativeBands>& dynamic={},RoomMix room={},bool bypass_effects=false) noexcept {
        const auto hr=with_user_store(endpoint,[&](IPropertyStore* store,std::u16string_view) noexcept {
            return publisher.publish_checked(store,rate,channels,domain,first,second,
                [&]() noexcept {return verify_startup_endpoint(endpoint,expected);},dynamic,room,bypass_effects);
        });
        if(hr==HRESULT_FROM_WIN32(ERROR_DEVICE_NOT_CONNECTED)||hr==E_UNEXPECTED||hr==E_INVALIDARG)
            lease.release();
        return hr;
    }
};
// Startup/relock occurs off the realtime thread. Never activate a damaged or
// wrong-endpoint property. A stereo-only profile cannot be silently applied
// to mono. Leave the caller's candidate unchanged on rejection.
inline HRESULT startup_profile(IPropertyStore* store,std::u16string_view endpoint,unsigned rate,unsigned channels,wire::NativeProfile& candidate) noexcept {
    wire::NativeProfile next{};
    auto hr=read_profile_property(store,endpoint,next);if(hr!=S_OK)return hr;
    Prepared a{},b{};
    if((channels!=1&&channels!=2)||((next.domain||next.room!=RoomMix{})&&channels!=2)||
       (next.dynamic&&!wire::valid_native_bands(*next.dynamic,rate))||
       !EditorModel::coefficients(next.first,rate,a)||
       (next.domain&&!EditorModel::coefficients(next.second,rate,b)))return E_INVALIDARG;
    candidate=next;return S_OK;
}
// Check static ownership on both sides of an advanced transaction.
// A post-commit mismatch is an ambiguous outcome: stop the writer, do
// not report success or attempt to roll back another writer's settings.
// CAPX does not expose a cross-property atomic compare-and-swap.
template<class Matches>
HRESULT verify_confirmed_profile(IPropertyStore* store,std::u16string_view id,unsigned rate,unsigned channels,
                                 Matches&& matches) noexcept {
    wire::NativeProfile current{};
    const auto hr=startup_profile(store,id,rate,channels,current);
    if(hr!=S_OK)return FAILED(hr)?hr:HRESULT_FROM_WIN32(ERROR_REVISION_MISMATCH);
    return matches(current)?S_OK:HRESULT_FROM_WIN32(ERROR_REVISION_MISMATCH);
}
template<class Matches,class Action>
HRESULT with_confirmed_profile(IPropertyStore* store,std::u16string_view id,unsigned rate,unsigned channels,
                               Matches&& matches,Action&& action) noexcept {
    const auto verify=[&]() noexcept {
        return verify_confirmed_profile(store,id,rate,channels,matches);
    };
    auto hr=verify();if(hr!=S_OK)return hr;
    const auto result=action();
    if(result!=S_OK&&result!=S_FALSE)return require_complete(result);
    hr=verify();return hr==S_OK?result:hr;
}
inline HRESULT startup_endpoint_profile(IMMDevice* endpoint,std::wstring_view id,unsigned rate,unsigned channels,wire::NativeProfile& candidate) noexcept {
    const auto verified=verify_startup_endpoint(endpoint,id);
    if(verified!=S_OK)return verified;
    // Windows wchar_t is UTF-16; copy code units without aliasing or allocation.
    static_assert(sizeof(wchar_t)==sizeof(char16_t));
    std::array<char16_t,wire::endpoint_limit> key{};
    for(std::size_t i=0;i<id.size();++i)key[i]=static_cast<char16_t>(id[i]);
    Microsoft::WRL::ComPtr<IPropertyStore> store;
    auto hr=open_user_profile_store(endpoint,STGM_READ,store.GetAddressOf());
    if(hr!=S_OK||!store)return hr==S_OK?E_UNEXPECTED:require_complete(hr);
    wire::NativeProfile next{};
    hr=startup_profile(store.Get(),{key.data(),id.size()},rate,channels,next);
    if(hr!=S_OK)return hr;
    hr=verify_startup_endpoint(endpoint,id);
    if(hr!=S_OK)return hr;
    candidate=next;return S_OK;
}

// Validate and submit on the serialized, non-RT control path. Busy leaves
// the last accepted revision intact; a later notification or relock can retry.
template<class Submit> HRESULT refresh_profile(IPropertyStore* store,std::u16string_view endpoint,unsigned rate,unsigned channels,uint64_t& accepted,Submit&& submit){
    wire::NativeProfile candidate{};
    const auto hr=startup_profile(store,endpoint,rate,channels,candidate);
    if(hr!=S_OK)return hr;
    if(candidate.sequence<=accepted)return S_FALSE;
    const auto rc=submit(candidate);
    if(rc==LJEQ_OK){accepted=candidate.sequence;return S_OK;}
    if(rc==LJEQ_BUSY)return HRESULT_FROM_WIN32(ERROR_BUSY);
    return rc==LJEQ_NO_MEMORY?E_OUTOFMEMORY:E_INVALIDARG;
}
// Volatile values are consumed only on notification, never on startup.
// The sequence identifies an already accepted persistent snapshot.
inline bool preview_notification(const APO_NOTIFICATION* n) noexcept {
    if(!n||n->type!=APO_NOTIFICATION_TYPE_SYSTEM_EFFECTS_PROPERTY_CHANGE)return false;
    const auto& p=n->audioSystemEffectsPropertyChange;
    return p.endpoint&&p.propertyStore&&p.propertyStoreContext==profile_context&&
        p.propertyStoreType==AUDIO_SYSTEMEFFECTS_PROPERTYSTORE_TYPE_VOLATILE&&
        p.propertyKey.fmtid==preview_key.fmtid&&p.propertyKey.pid==preview_key.pid;
}
inline bool profile_notification(const APO_NOTIFICATION* n) noexcept {
    if(!n||n->type!=APO_NOTIFICATION_TYPE_SYSTEM_EFFECTS_PROPERTY_CHANGE)return false;
    const auto& p=n->audioSystemEffectsPropertyChange;
    return p.endpoint&&p.propertyStore&&p.propertyStoreContext==profile_context&&
        p.propertyStoreType==AUDIO_SYSTEMEFFECTS_PROPERTYSTORE_TYPE_USER&&
        p.propertyKey.fmtid==profile_key.fmtid&&p.propertyKey.pid==profile_key.pid;
}

}
