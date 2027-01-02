#pragma once
#include "apo_property_store.hpp"
#include <ljeq/dynamic_eq.hpp>

namespace ljeq::windows {
// Separate startup-only CAPX property. Existing static profile wire and
// revision delivery are unchanged. A missing/invalid value disables all
// advanced effects. Never change algorithmic delay on an active stream.
inline constexpr PROPERTYKEY advanced_key={profile_context,3};
struct AdvancedProfile {
    bool peak_guard=false;
    double ceiling=-1.,release=100.;
    std::array<ljeq_dynamic_band_v1,LJEQ_DYNAMIC_SLOTS> bands{};
};
inline bool valid_advanced(const AdvancedProfile& p,unsigned rate) noexcept {
    if(rate<44100||rate>192000||!wire::range(p.ceiling,-12,0)||!wire::range(p.release,10,1000))return false;
    for(unsigned i=0;i<p.bands.size();++i){
        const auto& b=p.bands[i];
        if(!b.struct_size)continue;
        DynamicEq::PreparedBand prepared{};
        if(!DynamicEq::prepare(rate,i,b,prepared))return false;
    }
    return true;
}
inline constexpr uint32_t advanced_magic=0x41514a4c;
inline constexpr std::size_t advanced_header=32,advanced_band_bytes=56;
inline constexpr std::size_t advanced_max=advanced_header+2*wire::endpoint_limit+LJEQ_DYNAMIC_SLOTS*advanced_band_bytes+4;
using AdvancedBytes=std::array<uint8_t,advanced_max>;
inline std::size_t encode_advanced(std::u16string_view id,const AdvancedProfile& value,AdvancedBytes& bytes) noexcept {
    if(!wire::valid_endpoint(id)||!valid_advanced(value,44100))return 0;
    const auto n=advanced_header+2*id.size()+LJEQ_DYNAMIC_SLOTS*advanced_band_bytes+4;
    std::span<uint8_t> out(bytes);std::size_t p=0;
    auto u32=[&](uint32_t v){wire::put(out,p,v,4);};
    auto f64=[&](double v){wire::put(out,p,std::bit_cast<uint64_t>(v),8);};
    u32(advanced_magic);u32(1);u32(static_cast<uint32_t>(id.size()));u32(value.peak_guard?1u:0u);
    f64(value.ceiling);f64(value.release);
    for(auto c:id)wire::put(out,p,c,2);
    for(const auto& b:value.bands){
        // Canonical absent record: zero presence and a zero payload.
        if(!b.struct_size){u32(0);u32(0);for(unsigned j=0;j<6;++j)f64(0);continue;}
        u32(1);u32(b.enabled);f64(b.hz);f64(b.q);f64(b.threshold_db);f64(b.range_db);f64(b.attack_ms);f64(b.release_ms);
    }
    u32(wire::crc(out.first(p)));return p==n?n:0;
}
inline bool decode_advanced(std::span<const uint8_t> in,std::u16string_view id,unsigned rate,AdvancedProfile& out) noexcept {
    if(!wire::valid_endpoint(id)||in.size()!=advanced_header+2*id.size()+LJEQ_DYNAMIC_SLOTS*advanced_band_bytes+4)return false;
    std::size_t p=0;auto u32=[&](){return static_cast<uint32_t>(wire::get(in,p,4));};
    auto f64=[&](){return std::bit_cast<double>(wire::get(in,p,8));};
    if(u32()!=advanced_magic||u32()!=1||u32()!=id.size())return false;
    const auto enabled=u32();if(enabled>1)return false;
    AdvancedProfile candidate{};candidate.peak_guard=enabled!=0;candidate.ceiling=f64();candidate.release=f64();
    for(auto c:id)if(wire::get(in,p,2)!=c)return false;
    for(auto& b:candidate.bands){
        const auto present=u32();b.enabled=u32();b.hz=f64();b.q=f64();b.threshold_db=f64();b.range_db=f64();b.attack_ms=f64();b.release_ms=f64();
        if(present>1)return false;
        if(!present){
            if(b.enabled||b.hz!=0||b.q!=0||b.threshold_db!=0||b.range_db!=0||b.attack_ms!=0||b.release_ms!=0)return false;
            b={};
        }else b.struct_size=sizeof(b);
    }
    const auto sum=wire::crc(in.first(p));if(u32()!=sum||!valid_advanced(candidate,rate))return false;
    out=candidate;return true;
}
// Read only the endpoint-bound advanced property; malformed data is rejected.
inline HRESULT read_advanced_property(IPropertyStore* store,std::u16string_view id,unsigned rate,AdvancedProfile& out) noexcept {
    if(!store)return E_POINTER;
    PropertyValue v;const auto hr=store->GetValue(advanced_key,&v.value);if(hr!=S_OK)return require_complete(hr);
    if(v.value.vt==VT_EMPTY)return S_FALSE;
    if(v.value.vt!=VT_LPWSTR||!v.value.pwszVal)return E_INVALIDARG;
    const auto* chars=v.value.pwszVal;std::size_t n=0;
    while(n<=advanced_max*2&&chars[n])++n;
    if(!n||n>advanced_max*2||n%2)return E_INVALIDARG;
    AdvancedBytes bytes{};
    auto hex=[](wchar_t c){return c>=L'0'&&c<=L'9'?int(c-L'0'):c>=L'a'&&c<=L'f'?int(c-L'a'+10):-1;};
    for(std::size_t i=0;i<n/2;++i){const int a=hex(chars[2*i]),b=hex(chars[2*i+1]);if(a<0||b<0)return E_INVALIDARG;bytes[i]=static_cast<uint8_t>((a<<4)|b);}
    return decode_advanced(std::span(bytes).first(n/2),id,rate,out)?S_OK:E_INVALIDARG;
}
// Caller must hold the existing LJ-EQ writer lease. Never replace an
// unrecognized/corrupt value, and distinguish stored from applied settings.
// This property is consumed at the next stream lock, not during playback.
template<class Verify>
HRESULT publish_advanced_property_checked(IPropertyStore* store,std::u16string_view id,unsigned rate,
                                          const AdvancedProfile& candidate,Verify&& verify) noexcept {
    if(!store)return E_POINTER;
    if(!valid_advanced(candidate,rate))return E_INVALIDARG;
    AdvancedBytes expected{},actual{};
    const auto size=encode_advanced(id,candidate,expected);if(!size)return E_INVALIDARG;
    AdvancedProfile previous{};
    auto hr=read_advanced_property(store,id,rate,previous);
    if(hr!=S_OK&&hr!=S_FALSE)return FAILED(hr)?hr:E_FAIL;
    if(hr==S_OK&&encode_advanced(id,previous,actual)==size&&
        std::equal(expected.begin(),expected.begin()+size,actual.begin())){
        hr=require_complete(verify());return hr==S_OK?S_FALSE:hr;
    }
    std::array<wchar_t,advanced_max*2+1> chars{};
    constexpr wchar_t hex[]=L"0123456789abcdef";
    for(std::size_t i=0;i<size;++i){chars[2*i]=hex[expected[i]>>4];chars[2*i+1]=hex[expected[i]&15];}
    PropertyValue value;hr=InitPropVariantFromString(chars.data(),&value.value);
    if(hr!=S_OK)return FAILED(hr)?hr:E_FAIL;
    // The store read may have blocked during disconnect. Verify immediately
    // before mutation and again after exact readback. A late route failure
    // is ambiguous persistence, not permission to undo or retry the write.
    hr=require_complete(verify());if(hr!=S_OK)return hr;
    hr=store->SetValue(advanced_key,value.value);
    if(hr!=S_OK)return FAILED(hr)?hr:E_FAIL;
    hr=store->Commit();if(hr!=S_OK)return FAILED(hr)?hr:E_FAIL;
    AdvancedProfile readback{};hr=read_advanced_property(store,id,rate,readback);
    if(hr!=S_OK)return FAILED(hr)?hr:E_FAIL;
    if(encode_advanced(id,readback,actual)!=size||
        !std::equal(expected.begin(),expected.begin()+size,actual.begin()))return HRESULT_FROM_WIN32(ERROR_WRITE_FAULT);
    return require_complete(verify());
}
inline HRESULT publish_advanced_property(IPropertyStore* store,std::u16string_view id,unsigned rate,const AdvancedProfile& candidate) noexcept {
    return publish_advanced_property_checked(store,id,rate,candidate,[]() noexcept {return S_OK;});
}
// One short-lived transaction on an explicitly selected active render
// endpoint. No device activation, registry writes or service restart.
// Caller must authorize the native route and use the actual mix rate.
// A busy static-profile writer must release its lease before this operation.
inline HRESULT publish_endpoint_advanced(IMMDevice* endpoint,std::wstring_view id,unsigned rate,const AdvancedProfile& candidate) noexcept {
    if(!endpoint||id.empty()||id.size()>wire::endpoint_limit||!valid_advanced(candidate,rate))return E_INVALIDARG;
    std::array<char16_t,wire::endpoint_limit> key{};
    for(std::size_t i=0;i<id.size();++i)key[i]=static_cast<char16_t>(id[i]);
    const std::u16string_view expected{key.data(),id.size()};
    if(!wire::valid_endpoint(expected))return E_INVALIDARG;
    auto hr=verify_startup_endpoint(endpoint,id);
    if(hr!=S_OK)return hr;
    NativeWriterLease lease;
    hr=lease.acquire();if(hr!=S_OK)return hr;
    Microsoft::WRL::ComPtr<IPropertyStore> store;
    hr=open_user_profile_store(endpoint,STGM_READWRITE,store.GetAddressOf());
    if(hr!=S_OK||!store)return hr==S_OK?E_UNEXPECTED:require_complete(hr);
    hr=verify_startup_endpoint(endpoint,id);
    if(hr!=S_OK)return hr;
    return publish_advanced_property_checked(store.Get(),expected,rate,candidate,
        [&]() noexcept {return verify_startup_endpoint(endpoint,id);});
}
inline HRESULT startup_advanced(IMMDevice* endpoint,std::wstring_view id,unsigned rate,AdvancedProfile& out) noexcept {
    const auto verified=verify_startup_endpoint(endpoint,id);
    if(verified!=S_OK)return verified;
    std::array<char16_t,wire::endpoint_limit> key{};
    for(std::size_t i=0;i<id.size();++i)key[i]=static_cast<char16_t>(id[i]);
    Microsoft::WRL::ComPtr<IPropertyStore> store;
    auto hr=open_user_profile_store(endpoint,STGM_READ,store.GetAddressOf());
    if(hr!=S_OK||!store)return hr==S_OK?E_UNEXPECTED:require_complete(hr);
    AdvancedProfile next{};
    hr=read_advanced_property(store.Get(),{key.data(),id.size()},rate,next);
    if(hr!=S_OK)return hr;
    hr=verify_startup_endpoint(endpoint,id);
    if(hr!=S_OK)return hr;
    out=next;return S_OK;
}
}
