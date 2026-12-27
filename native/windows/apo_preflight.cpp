// Read-only compatibility diagnostic. No registration, registry writes,
// elevation, audible playback, property changes or service restarts.
#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include "apo_advanced_property.hpp"
#include "native_preflight.hpp"
#include "apo_trial_id.hpp"
#include <sstream>
#include <iostream>
#include <iomanip>
#include <mmdeviceapi.h>
#include <functiondiscoverykeys_devpkey.h>
#include <audioclient.h>
#include <devicetopology.h>
#include "endpoint_interface_match.hpp"
#include <cfgmgr32.h>
#include <initguid.h>
#include <devpkey.h>
#include <ljeq/wave_format.hpp>
#include <ljeq/deployment_gate.hpp>
using Microsoft::WRL::ComPtr;
namespace {
HRESULT protected_audio_policy() noexcept {
    DWORD disabled=0,bytes=sizeof(disabled);
    const auto status=RegGetValueW(HKEY_LOCAL_MACHINE,
        L"SOFTWARE\\Microsoft\\Windows\\CurrentVersion\\Audio",
        L"DisableProtectedAudioDG",RRF_RT_REG_DWORD|RRF_SUBKEY_WOW6464KEY,
        nullptr,&disabled,&bytes);
    return ljeq::windows::protected_audio_policy_result(status,bytes,disabled);
}
void report(std::wostream& out,const wchar_t* label,HRESULT hr){out<<label<<L": 0x"<<std::hex<<std::uppercase<<std::setw(8)<<std::setfill(L'0')<<static_cast<unsigned long>(hr)<<std::dec<<L"\n";}
ljeq::deployment::Inventory inventory(std::wostream& out,std::wstring_view endpoint,bool* isolated=nullptr,
                                     std::vector<ljeq::deployment::FxSlotSnapshot>* snapshot=nullptr){
    using namespace ljeq::deployment;
    Inventory result;
    if(isolated)*isolated=false;
    if(snapshot)snapshot->clear();
    constexpr std::wstring_view prefix=L"{0.0.0.00000000}.";
    if(endpoint.size()!=prefix.size()+38||!endpoint.starts_with(prefix)||
       !ljeq::effects::guid_text(endpoint.substr(prefix.size()))){result.complete=false;return result;}
    const auto key=std::wstring(L"SOFTWARE\\Microsoft\\Windows\\CurrentVersion\\MMDevices\\Audio\\Render\\")+std::wstring(endpoint.substr(endpoint.size()-38))+L"\\FxProperties";
    HKEY raw=nullptr;
    const auto status=RegOpenKeyExW(HKEY_LOCAL_MACHINE,key.c_str(),0,KEY_QUERY_VALUE|KEY_WOW64_64KEY,&raw);
    // A missing legacy key is not proof that a CAPX driver has no effects.
    if(status!=ERROR_SUCCESS){result.complete=false;return result;}
    struct Close{HKEY h;~Close(){RegCloseKey(h);}} close{raw};
    SlotRead legacy_endpoint=SlotRead::unknown,composite_endpoint=SlotRead::unknown;
    std::vector<wchar_t> endpoint_chain;
    for(auto slot:ljeq::effects::slots){
        const auto name=std::wstring(L"{d04e05a6-594b-4fb6-a80d-01af5eed7d1d},")+std::to_wstring(slot.id);
        std::array<wchar_t,4096> data{};DWORD bytes=sizeof(data),type=0;
        const auto rc=RegQueryValueExW(raw,name.c_str(),nullptr,&type,reinterpret_cast<BYTE*>(data.data()),&bytes);
        auto* endpoint_status=slot.id==7?&legacy_endpoint:slot.id==15?&composite_endpoint:nullptr;
        if(rc==ERROR_FILE_NOT_FOUND){
            if(snapshot)snapshot->push_back({slot.id,SlotRead::absent,{}});
            if(endpoint_status)*endpoint_status=SlotRead::absent;result.record(SlotRead::absent);continue;
        }
        if(rc!=ERROR_SUCCESS||type!=(slot.composite?REG_MULTI_SZ:REG_SZ)||bytes>sizeof(data)||bytes%sizeof(wchar_t)){
            if(snapshot)snapshot->push_back({slot.id,SlotRead::unknown,{}});
            result.record(SlotRead::unknown);continue;
        }
        const auto values=std::span(data).first(bytes/sizeof(wchar_t));
        if(snapshot)snapshot->push_back({slot.id,SlotRead::present,std::vector<wchar_t>(values.begin(),values.end())});
        result.record(SlotRead::present,values,slot.composite);
        if(endpoint_status&&ljeq::effects::valid_list(values,slot.composite)){
            *endpoint_status=SlotRead::present;
            if(slot.id==15)endpoint_chain.assign(values.begin(),values.end());
        }
        ljeq::effects::for_each(values,slot.composite,[&](std::wstring_view id){out<<L"FX slot "<<slot.id<<L": "<<id<<(Inventory::is_native(id)?L" (LJ-EQ)":Inventory::is_external_eq(id)?L" (Equalizer APO class ID)":L" (unclassified effect)")<<L"\n";});
    }
    if(isolated)*isolated=isolated_endpoint_chain(result,legacy_endpoint,composite_endpoint,endpoint_chain);
    unsigned own_in_endpoint=0;
    if(composite_endpoint==SlotRead::present)ljeq::effects::for_each(endpoint_chain,true,[&](std::wstring_view id){if(Inventory::is_native(id))++own_in_endpoint;});
    if(result.complete){
        const auto plan=plan_endpoint_chain(legacy_endpoint,composite_endpoint,endpoint_chain,result.native_count-own_in_endpoint);
        out<<L"Composite endpoint chain review (simulation): ";
        switch(plan.status){
            case ChainStatus::candidate_only:out<<L"ordered append model only; "<<plan.original.size()<<L" existing entries preserved";break;
            case ChainStatus::already_present:out<<L"LJ-EQ CLSID already in list";break;
            case ChainStatus::ambiguous:out<<L"legacy overlap, duplicate or other native stage; no append proposed";break;
            case ChainStatus::malformed:out<<L"malformed or oversized list";break;
            case ChainStatus::unknown:out<<L"insufficient explicit composite chain";break;
        }
        out<<L"\n";
    }
    out<<L"LJ-EQ registered CLSID occurrences in inspected slots: "<<result.native_count<<L"\n";
    out<<L"Equalizer APO class ID occurrences: "<<result.external_eq_count<<L"\n";
    if(result.external_eq_count)out<<L"Existing equalizer route detected; preserve until verified native handoff. Do not disable OEM effects.\n";
    else out<<L"No known Equalizer APO class ID in inspected slots; other equalizers may still be present.\n";
    out<<L"Preferred native engine handoff is not authorized by detection alone.\n";
    return result;
}
// A non-persistent shared render client, initialized but NEVER started.
// This is advisory: Windows may not expose effect discovery, or an exclusive
// application may be using the endpoint. Do not retry in the audio callback.
void inspect_stream_effects(std::wostream& out,IAudioClient* client,const WAVEFORMATEX* format,
                            ljeq::windows::StreamEqInventory* eq){
    if(eq)*eq={};
    const auto hr=client->Initialize(AUDCLNT_SHAREMODE_SHARED,AUDCLNT_STREAMFLAGS_NOPERSIST,1000000,0,format,nullptr);
    if(hr!=S_OK){report(out,L"Shared stream effect discovery unavailable",ljeq::windows::require_complete(hr));return;}
    ComPtr<IAudioEffectsManager> manager;
    auto status=client->GetService(IID_PPV_ARGS(manager.GetAddressOf()));
    if(status!=S_OK||!manager){report(out,L"Windows audio effects service unavailable",status==S_OK?E_UNEXPECTED:ljeq::windows::require_complete(status));return;}
    AUDIO_EFFECT* raw=nullptr;UINT32 count=0;
    status=manager->GetAudioEffects(&raw,&count);
    struct Free{AUDIO_EFFECT* p;~Free(){CoTaskMemFree(p);}} owner{raw};
    if(status!=S_OK){report(out,L"Stream effect discovery",ljeq::windows::require_complete(status));return;}
    if(count>1024||(count&&!raw)){out<<L"Stream effect inventory invalid or exceeds bound.\n";return;}
    out<<L"Shared stream reported effect types: "<<count<<L"\n";
    if(eq)eq->available=true;
    for(UINT32 i=0;i<count;++i){
        if(eq&&raw[i].id==LJEQ_EQUALIZER_EFFECT){
            ++eq->count;
            if(raw[i].state==AUDIO_EFFECT_STATE_ON)++eq->active;
        }
        std::array<wchar_t,40> id{};
        if(!StringFromGUID2(raw[i].id,id.data(),static_cast<int>(id.size()))){out<<L"  Unknown effect type\n";continue;}
        const auto state=raw[i].state==AUDIO_EFFECT_STATE_ON?L"on":raw[i].state==AUDIO_EFFECT_STATE_OFF?L"off":L"unknown";
        out<<L"  Effect type "<<id.data()<<(raw[i].id==LJEQ_EQUALIZER_EFFECT?L" (equalizer type; provider unknown)":L"")<<L"; state: "<<state<<L"; controllable: "<<(raw[i].canSetState?L"yes":L"no")<<L"\n";
    }
    out<<L"Effect type GUIDs are not APO CLSIDs. This session does not establish another app's effect chain, processing order, or audible EQ.\n";
}
bool inspect_format(std::wostream& out,IMMDevice* endpoint,bool& supported,ljeq::WaveFormat& format,bool discover=true,
                    ljeq::windows::StreamEqInventory* eq=nullptr){
    supported=false;format={};
    if(!endpoint)return false;
    ComPtr<IAudioClient> client;
    auto hr=endpoint->Activate(__uuidof(IAudioClient),CLSCTX_ALL,nullptr,reinterpret_cast<void**>(client.GetAddressOf()));
    if(hr!=S_OK||!client){report(out,L"Audio client",hr==S_OK?E_UNEXPECTED:ljeq::windows::require_complete(hr));return false;}
    WAVEFORMATEX* raw=nullptr;hr=client->GetMixFormat(&raw);
    struct Free{WAVEFORMATEX* p;~Free(){CoTaskMemFree(p);}} owner{raw};
    if(hr!=S_OK||!raw){report(out,L"Mix format",hr==S_OK?E_UNEXPECTED:ljeq::windows::require_complete(hr));return false;}
    ljeq::WaveFormat f{};
    if(raw->cbSize>4096||!ljeq::parse_wave_format({reinterpret_cast<const uint8_t*>(raw),18u+raw->cbSize},f)){supported=false;return true;}
    out<<L"Mix: "<<f.rate<<L" Hz, "<<f.channels<<L" channels, "<<f.container_bits<<L" bits\n";
    supported=f.type==ljeq::SampleType::ieee_float&&(f.channels==1||f.channels==2)&&f.rate>=44100&&f.rate<=192000;
    format=f;
    if(supported&&discover)inspect_stream_effects(out,client.Get(),raw,eq);
    return true;
}
// The PnP endpoint is a software device. Trace the actual parent chain
// rather than guessing the Realtek model from the endpoint friendly name.
// Report only a MEDIA-class ancestor, never select an unrelated adapter.
bool print_device_property(std::wostream& out,DEVINST node,const DEVPROPKEY& key,const wchar_t* label,bool multi){
    std::array<wchar_t,4096> data{};
    ULONG bytes=sizeof(data);DEVPROPTYPE type=0;
    const auto status=CM_Get_DevNode_PropertyW(node,&key,&type,reinterpret_cast<PBYTE>(data.data()),&bytes,0);
    if(status!=CR_SUCCESS||type!=(multi?DEVPROP_TYPE_STRING_LIST:DEVPROP_TYPE_STRING)||
       !bytes||bytes>sizeof(data)||bytes%sizeof(wchar_t))return false;
    const auto n=bytes/sizeof(wchar_t);
    if(data[n-1]!=0||(multi&&(n<2||data[n-2]!=0)))return false;
    // Reject malformed values before printing any candidate hardware ID.
    const std::size_t limit=multi?n-1:n;
    std::size_t at=0;
    while(at<limit){
        auto end=at;while(end<limit&&data[end])++end;
        if(end==at||end==limit||(!multi&&end!=n-1))return false;
        at=end+1;
    }
    if(at!=limit||!data[0])return false;
    for(at=0;at<limit;){
        auto end=at;while(data[end])++end;
        out<<label<<L": "<<std::wstring_view(data.data()+at,end-at)<<L"\n";
        at=end+1;
    }
    return true;
}
// Enumerate direct children of the verified MEDIA devnode. These are actual
// PnP relations, not a search for all devices whose names contain Realtek.
// Component INF names are not necessarily the parent extension INF names.
bool inspect_components(std::wostream& out,DEVINST parent,DEVINST endpoint){
    DEVINST child=0;auto rc=CM_Get_Child(&child,parent,0);
    if(rc==CR_NO_SUCH_DEVNODE){out<<L"PnP component inventory unavailable: no children returned.\n";return false;}
    std::array<DEVINST,128> seen{};
    unsigned count=0,components=0;bool endpoint_seen=false,complete=true;
    while(rc==CR_SUCCESS&&count<seen.size()){
        if(child==parent||std::find(seen.begin(),seen.begin()+count,child)!=seen.begin()+count){complete=false;break;}
        seen[count++]=child;
        DEVINST actual_parent=0;
        if(CM_Get_Parent(&actual_parent,child,0)!=CR_SUCCESS||actual_parent!=parent){complete=false;break;}
        endpoint_seen|=child==endpoint;
        std::array<wchar_t,MAX_DEVICE_ID_LEN> id{};
        if(CM_Get_Device_IDW(child,id.data(),static_cast<ULONG>(id.size()),0)!=CR_SUCCESS)complete=false;
        else if(CompareStringOrdinal(id.data(),14,L"SWD\\DRIVERENUM",14,TRUE)==CSTR_EQUAL&&id[14]==L'\\'){
            ++components;
            out<<L"Software component "<<components<<L":\n";
            if(!print_device_property(out,child,DEVPKEY_Device_FriendlyName,L"  Name",false))
                (void)print_device_property(out,child,DEVPKEY_Device_DeviceDesc,L"  Description",false);
            if(!print_device_property(out,child,DEVPKEY_Device_DriverInfPath,L"  Component INF",false))complete=false;
            (void)print_device_property(out,child,DEVPKEY_Device_DriverProvider,L"  Provider",false);
            (void)print_device_property(out,child,DEVPKEY_Device_DriverVersion,L"  Version",false);
            (void)print_device_property(out,child,DEVPKEY_Device_MatchingDeviceId,L"  Matching ID",false);
        }
        DEVINST next=0;rc=CM_Get_Sibling(&next,child,0);child=next;
    }
    if(rc!=CR_NO_SUCH_DEVNODE)complete=false;
    out<<L"PnP direct children: "<<count<<L"; software components: "<<components
       <<L"; endpoint direct child: "<<(endpoint_seen?L"yes":L"no")
       <<L"; traversal complete: "<<(complete?L"yes":L"no")<<L"\n";
    out<<L"Component inventory is not proof of all installed extensions or active effects.\n";
    return complete;
}
// Resolve the documented DeviceTopology connection, then require an exact
// present and enabled interface on the already identified MEDIA devnode.
// DeviceTopology identifiers are opaque; never construct a link from a
// friendly name, GUID suffix, or an arbitrary enabled interface.
bool read_connected_interface(std::wostream& out,IMMDevice* endpoint,std::wstring media_id,std::wstring& verified,bool& usb_speaker){
    usb_speaker=false;
    verified.clear();
    const auto fail=[&](const wchar_t* stage){
        out<<L"Connected MEDIA interface stage: "<<stage<<L"\n";return false;
    };
    const auto cm_fail=[&](const wchar_t* stage,CONFIGRET status){
        out<<L"Connected MEDIA interface CONFIGRET "<<stage<<L": 0x"
           <<std::hex<<std::uppercase<<static_cast<unsigned long>(status)<<std::dec<<L"\n";
        return false;
    };
    if(!endpoint||media_id.empty()||media_id.size()>=MAX_DEVICE_ID_LEN)
        return fail(L"MEDIA identity unavailable");
    ComPtr<IDeviceTopology> topology;
    auto hr=endpoint->Activate(__uuidof(IDeviceTopology),CLSCTX_ALL,nullptr,
        reinterpret_cast<void**>(topology.GetAddressOf()));
    if(hr!=S_OK||!topology){report(out,L"Topology Activate",hr);return fail(L"topology unavailable");}
    UINT count=0;
    hr=topology->GetConnectorCount(&count);
    if(hr!=S_OK){report(out,L"Topology GetConnectorCount",hr);return false;}
    out<<L"Topology connector count: "<<count<<L"\n";
    if(count!=1)return fail(L"connector count not uniquely one");
    ComPtr<IConnector> connector;
    hr=topology->GetConnector(0,connector.GetAddressOf());
    if(hr!=S_OK||!connector){report(out,L"Topology GetConnector",hr);return fail(L"connector unavailable");}
    BOOL connected=FALSE;
    hr=connector->IsConnected(&connected);
    if(hr!=S_OK){report(out,L"Topology IsConnected",hr);return false;}
    if(!connected)return fail(L"connector disconnected");
    LPWSTR raw=nullptr;
    hr=connector->GetDeviceIdConnectedTo(&raw);
    struct Free{LPWSTR p;~Free(){CoTaskMemFree(p);}} owner{raw};
    if(hr!=S_OK||!raw){report(out,L"Topology GetDeviceIdConnectedTo",hr);return fail(L"connected device ID unavailable");}
    const std::wstring_view opaque(raw);
    if(opaque.empty()||opaque.size()>4096)return fail(L"connected device ID invalid length");
    std::wstring_view link=opaque;
    const wchar_t* interface_path=raw;
    // Core Audio exposes an opaque adapter device ID. Its documented use is
    // IMMDeviceEnumerator::GetDevice, not necessarily a PnP symbolic link.
    // Report the ID locally for review; any observed wrapper correlation is advisory.
    out<<L"Topology connected device ID (opaque): "<<link<<L"\n";
    GUID category{};DEVPROPTYPE type=0;ULONG bytes=sizeof(category);
    auto rc=CM_Get_Device_Interface_PropertyW(interface_path,&DEVPKEY_DeviceInterface_ClassGuid,&type,
        reinterpret_cast<PBYTE>(&category),&bytes,0);
    // Observed adapter IDs may wrap a PnP path in "{2}.". This is not a
    // documented Core Audio identifier format. Treat the unwrapped path
    // solely as an advisory candidate, never as installation authorization.
    // Require the exact present/enabled interface on the resolved MEDIA node.
    constexpr std::wstring_view wrapper=L"{2}.";
    constexpr std::wstring_view path_prefix=L"\\\\?\\";
    constexpr auto wrapped_candidate=[](std::wstring_view value) {
        return value.starts_with(L"{2}.\\\\?\\") && value.size()>8;
    };
    static_assert(wrapped_candidate(L"{2}.\\\\?\\device"));
    static_assert(!wrapped_candidate(L"{3}.\\\\?\\device"));
    static_assert(!wrapped_candidate(L"{2}.device"));
    static_assert(!wrapped_candidate(L"{2}.\\\\?\\"));
    bool advisory_wrapper=false;
    if(rc==CR_NO_SUCH_DEVICE_INTERFACE&&wrapped_candidate(opaque)){
        link=opaque.substr(wrapper.size());
        if(!link.starts_with(path_prefix))return fail(L"wrapped interface path invalid");
        interface_path=raw+wrapper.size();
        category={};type=0;bytes=sizeof(category);
        rc=CM_Get_Device_Interface_PropertyW(interface_path,&DEVPKEY_DeviceInterface_ClassGuid,&type,
            reinterpret_cast<PBYTE>(&category),&bytes,0);
        advisory_wrapper=true;
        out<<L"Observed Core Audio wrapper; testing exact PnP candidate (advisory only).\n";
    }
    if(rc!=CR_SUCCESS)return cm_fail(L"ClassGuid",rc);
    if(type!=DEVPROP_TYPE_GUID||bytes!=sizeof(category))return fail(L"ClassGuid property type or size invalid");
    // Retry only the documented size/list race, with a strict buffer bound.
    for(unsigned attempt=0;attempt<3;++attempt){
        ULONG chars=0;
        rc=CM_Get_Device_Interface_List_SizeW(&chars,&category,media_id.data(),
            CM_GET_DEVICE_INTERFACE_LIST_PRESENT);
        if(rc!=CR_SUCCESS)return cm_fail(L"ListSize",rc);
        if(!chars||chars>65536)return fail(L"interface list size outside bounds");
        std::vector<wchar_t> links(chars);
        rc=CM_Get_Device_Interface_ListW(&category,media_id.data(),links.data(),
            chars,CM_GET_DEVICE_INTERFACE_LIST_PRESENT);
        if(rc==CR_BUFFER_SMALL)continue;
        if(rc!=CR_SUCCESS)return cm_fail(L"List",rc);
        if(!ljeq::windows::unique_interface_link(links,link))
            return fail(L"no unique exact match in present MEDIA interface list");
        DEVPROP_BOOLEAN enabled=DEVPROP_FALSE;type=0;bytes=sizeof(enabled);
        rc=CM_Get_Device_Interface_PropertyW(interface_path,&DEVPKEY_DeviceInterface_Enabled,&type,
            reinterpret_cast<PBYTE>(&enabled),&bytes,0);
        if(rc!=CR_SUCCESS)return cm_fail(L"Enabled",rc);
        if(type!=DEVPROP_TYPE_BOOLEAN||bytes!=sizeof(enabled))return fail(L"Enabled property type or size invalid");
        if(enabled!=DEVPROP_TRUE)return fail(L"interface not enabled");
        if(advisory_wrapper)out<<L"Wrapped candidate independently matched present/enabled MEDIA interface; undocumented mapping, review only.\n";
        // Match the three selectors from USB-ApoExtension.inf.template.
        // Read the reference as a PnP property. Never parse a symbolic link.
        constexpr GUID audio={0x6994ad04,0x93ef,0x11d0,{0xa3,0xcc,0x00,0xa0,0xc9,0x22,0x31,0x96}};
        constexpr GUID speaker={0xdff21ce1,0xf70f,0x11d0,{0xb9,0x17,0x00,0xa0,0xc9,0x22,0x31,0x96}};
        wchar_t reference[64]{};bytes=sizeof(reference);type=0;
        ComPtr<IConnector> other;ComPtr<IPart> part;GUID kind{};
        usb_speaker=category==audio&&
            CM_Get_Device_Interface_PropertyW(interface_path,&DEVPKEY_DeviceInterface_ReferenceString,
                &type,reinterpret_cast<PBYTE>(reference),&bytes,0)==CR_SUCCESS&&
            type==DEVPROP_TYPE_STRING&&bytes==sizeof(L"msft_topo")&&
            CompareStringOrdinal(reference,-1,L"msft_topo",-1,TRUE)==CSTR_EQUAL&&
            connector->GetConnectedTo(other.GetAddressOf())==S_OK&&other&&
            other.As(&part)==S_OK&&part&&part->GetSubType(&kind)==S_OK&&kind==speaker;
        verified.assign(link);return true;
    }
    return fail(L"interface list changed repeatedly");
}
bool inspect_driver(std::wostream& out,IPropertyStore* endpoint_properties,std::wstring_view endpoint_id,std::wstring& media_id){
    media_id.clear();
    // Resolve the actual software devnode, not a matching friendly name.
    // Some endpoints omit PKEY_Device_InstanceId. The SWD candidate must
    // exist in the live PnP tree and round-trip to the same instance ID.
    constexpr std::wstring_view prefix=L"SWD\\MMDEVAPI\\";
    if(endpoint_id.size()!=std::wstring_view(L"{0.0.0.00000000}.").size()+38||!endpoint_id.starts_with(L"{0.0.0.00000000}.")||
       !ljeq::effects::guid_text(endpoint_id.substr(endpoint_id.size()-38)))return false;
    std::wstring expected(prefix);expected.append(endpoint_id);
    ljeq::windows::PropertyValue value;
    if(endpoint_properties&&endpoint_properties->GetValue(PKEY_Device_InstanceId,&value.value)==S_OK&&
       value.value.vt==VT_LPWSTR&&value.value.pwszVal&&*value.value.pwszVal){
        if(CompareStringOrdinal(expected.c_str(),-1,value.value.pwszVal,-1,TRUE)!=CSTR_EQUAL){
            out<<L"PnP property conflicts with endpoint identity; review required.\n";return false;
        }
    }else out<<L"PnP instance property unavailable; checking exact software devnode.\n";
    if(expected.size()>=MAX_DEVICE_ID_LEN)return false;
    DEVINST node=0;
    if(CM_Locate_DevNodeW(&node,expected.data(),CM_LOCATE_DEVNODE_NORMAL)!=CR_SUCCESS){
        out<<L"PnP endpoint mapping unavailable; do not infer a hardware target.\n";return false;
    }
    std::array<wchar_t,MAX_DEVICE_ID_LEN> actual{};
    if(CM_Get_Device_IDW(node,actual.data(),static_cast<ULONG>(actual.size()),0)!=CR_SUCCESS||
       CompareStringOrdinal(expected.c_str(),-1,actual.data(),-1,TRUE)!=CSTR_EQUAL){
        out<<L"PnP endpoint identity mismatch; review required.\n";return false;
    }
    out<<L"PnP software endpoint identity verified.\n";
    const DEVINST endpoint_node=node;
    constexpr GUID media_class={0x4d36e96c,0xe325,0x11ce,{0xbf,0xc1,0x08,0x00,0x2b,0xe1,0x03,0x18}};
    std::array<DEVINST,16> seen{};
    for(unsigned depth=0;depth<seen.size();++depth){
        if(std::find(seen.begin(),seen.begin()+depth,node)!=seen.begin()+depth)break;
        seen[depth]=node;
        GUID cls{};DEVPROPTYPE type=0;ULONG bytes=sizeof(cls);
        if(CM_Get_DevNode_PropertyW(node,&DEVPKEY_Device_ClassGuid,&type,reinterpret_cast<PBYTE>(&cls),&bytes,0)==CR_SUCCESS&&
           type==DEVPROP_TYPE_GUID&&bytes==sizeof(cls)&&cls==media_class){
            out<<L"PnP MEDIA ancestor depth: "<<depth<<L" (candidate, not an installation target)\n";
            const bool ids=print_device_property(out,node,DEVPKEY_Device_HardwareIds,L"Hardware ID",true);
            const bool inf=print_device_property(out,node,DEVPKEY_Device_DriverInfPath,L"Driver INF",false);
            const bool version=print_device_property(out,node,DEVPKEY_Device_DriverVersion,L"Driver version",false);
            (void)print_device_property(out,node,DEVPKEY_Device_DriverProvider,L"Driver provider",false);
            (void)print_device_property(out,node,DEVPKEY_Device_MatchingDeviceId,L"Matching hardware ID",false);
            const bool section=print_device_property(out,node,DEVPKEY_Device_DriverInfSection,L"Driver INF section",false);
            std::array<wchar_t,MAX_DEVICE_ID_LEN> media{};
            if(CM_Get_Device_IDW(node,media.data(),static_cast<ULONG>(media.size()),0)==CR_SUCCESS&&media[0])
                media_id.assign(media.data());
            const bool children=inspect_components(out,node,endpoint_node);
            const bool complete=ids&&inf&&version&&section&&children&&!media_id.empty();
            if(!complete)out<<L"Incomplete driver identity or component inventory; do not generate an extension INF.\n";
            return complete;
        }
        DEVINST parent=0;
        if(CM_Get_Parent(&parent,node,0)!=CR_SUCCESS||parent==node)break;
        node=parent;
    }
    out<<L"No MEDIA-class ancestor resolved; OEM topology review required.\n";return false;
}
// Revalidate the exact default endpoint after the potentially slow PnP,
// registry and CAPX reads. Never present a stale inventory as a current one.
bool current_render_endpoint(IMMDeviceEnumerator* enumerator,std::wstring_view expected,ComPtr<IMMDevice>* verified=nullptr){
    if(verified)verified->Reset();
    if(!enumerator||expected.empty())return false;
    ComPtr<IMMDevice> current;
    if(enumerator->GetDefaultAudioEndpoint(eRender,eMultimedia,current.GetAddressOf())!=S_OK||!current)return false;
    DWORD state=0;
    if(current->GetState(&state)!=S_OK||state!=DEVICE_STATE_ACTIVE)return false;
    ComPtr<IMMEndpoint> render;
    EDataFlow flow=eAll;
    if(current.As(&render)!=S_OK||!render||render->GetDataFlow(&flow)!=S_OK||flow!=eRender)return false;
    LPWSTR id=nullptr;
    const auto hr=current->GetId(&id);
    struct Free{LPWSTR p;~Free(){CoTaskMemFree(p);}} owner{id};
    if(hr!=S_OK||!id||expected!=std::wstring_view(id))return false;
    if(verified)*verified=std::move(current);
    return true;
}
HRESULT system_effects_enabled(std::wstring_view endpoint){
    constexpr std::wstring_view prefix=L"{0.0.0.00000000}.";
    if(!endpoint.starts_with(prefix)||!ljeq::effects::guid_text(endpoint.substr(prefix.size())))return E_INVALIDARG;
    const auto key=std::wstring(L"SOFTWARE\\Microsoft\\Windows\\CurrentVersion\\MMDevices\\Audio\\Render\\")+
        std::wstring(endpoint.substr(prefix.size()))+L"\\FxProperties";
    DWORD disabled=0,bytes=sizeof(disabled);
    const auto status=RegGetValueW(HKEY_LOCAL_MACHINE,key.c_str(),
        L"{1da5d803-d492-4edd-8c23-e0c0ffee7f0e},5",RRF_RT_REG_DWORD|RRF_SUBKEY_WOW6464KEY,
        nullptr,&disabled,&bytes);
    return ljeq::windows::protected_audio_policy_result(status,bytes,disabled);
}
int inspect(std::wostream& out,ljeq::windows::NativePreflightReport& result,bool check_edit_access){
    auto& endpoint_id=result.endpoint;
    auto& lab_candidate=result.lab_candidate;
    auto hr=CoInitializeEx(nullptr,COINIT_MULTITHREADED);if(FAILED(hr)){report(out,L"COM",hr);return 2;}
    struct Apartment{~Apartment(){CoUninitialize();}} apartment;
    ComPtr<IMMDeviceEnumerator> enumerator;ComPtr<IMMDevice> endpoint;
    hr=CoCreateInstance(__uuidof(MMDeviceEnumerator),nullptr,CLSCTX_INPROC_SERVER,IID_PPV_ARGS(enumerator.GetAddressOf()));
    if(hr!=S_OK||!enumerator){report(out,L"Enumerator",hr==S_OK?E_UNEXPECTED:ljeq::windows::require_complete(hr));return 2;}
    hr=enumerator->GetDefaultAudioEndpoint(eRender,eMultimedia,endpoint.GetAddressOf());
    if(hr!=S_OK||!endpoint){report(out,L"Default render endpoint",hr==S_OK?E_UNEXPECTED:ljeq::windows::require_complete(hr));return 2;}
    LPWSTR raw=nullptr;hr=endpoint->GetId(&raw);
    struct Free{LPWSTR p;~Free(){CoTaskMemFree(p);}} owner{raw};
    if(hr!=S_OK||!raw||!*raw){report(out,L"Endpoint ID",hr==S_OK?E_UNEXPECTED:ljeq::windows::require_complete(hr));return 2;}
    std::wstring_view id(raw);endpoint_id.assign(id);
    out<<L"Endpoint: "<<id<<L"\n";
    const auto protection=protected_audio_policy();
    result.protection=protection;
    report(out,L"Protected audio test override check",protection);
    if(protection!=S_OK)out<<L"Protected audio policy is overridden or unverified; native lab admission blocked. No policy changes made.\n";
    if(!current_render_endpoint(enumerator.Get(),id)){out<<L"Default render endpoint changed or is inactive. Retry preflight.\n";return 5;}
    ComPtr<IPropertyStore> properties;
    if(endpoint->OpenPropertyStore(STGM_READ,properties.GetAddressOf())==S_OK&&properties){
        ljeq::windows::PropertyValue value;
        if(properties->GetValue(PKEY_Device_FriendlyName,&value.value)==S_OK&&value.value.vt==VT_LPWSTR&&value.value.pwszVal)out<<L"Name: "<<value.value.pwszVal<<L"\n";
    }else properties.Reset();
    std::wstring media_id,connected_interface;
    const bool driver_known=inspect_driver(out,properties.Get(),id,media_id);
    const bool interface_known=driver_known&&read_connected_interface(out,endpoint.Get(),media_id,connected_interface,result.usb_speaker);
    if(interface_known)out<<L"Connected MEDIA interface (present/enabled, exact match): "<<connected_interface<<L"\n";
    else out<<L"Connected MEDIA interface unresolved; do not infer endpoint topology or deployment scope.\n";
    out<<L"Connected interface evidence is advisory, not authorization to install an extension.\n";
    std::vector<ljeq::deployment::FxSlotSnapshot> fx_snapshot;
    const auto fx=inventory(out,id,nullptr,&fx_snapshot);
    result.native_seen=fx.native;
    result.external_seen=fx.external_eq_count!=0;
    result.system_effects=system_effects_enabled(id);
    report(out,L"System effects enabled check",result.system_effects);
    out<<L"USB extension interface and speaker match: "<<(result.usb_speaker?L"yes":L"no")<<L"\n";
    out<<L"Legacy FX inventory complete: "<<(fx.complete?L"yes":L"no")<<L"; native: "<<(fx.native?L"yes":L"no")<<L"; other effects: "<<(fx.foreign?L"yes":L"no")<<L"\n";
    ljeq::WaveFormat mix{};
    bool supported=false;const bool format_known=inspect_format(out,endpoint.Get(),supported,mix,true,&result.stream_eq);
    if(supported){result.rate=mix.rate;result.channels=mix.channels;}
    out<<L"Mix format supported: "<<(format_known?(supported?L"yes":L"no"):L"unknown")<<L"\n";
    // Apply the same final identity check to unsuccessful reviews. Otherwise
    // a missing CAPX context on a disconnected endpoint can be misreported
    // as a blocker for the newly selected endpoint. A supported mix must
    // also remain identical, even if Windows retains the endpoint ID.
    // This is a second read-only GetMixFormat, never stream initialization.
    const auto finish=[&](int code){
        ComPtr<IMMDevice> current;
        if(!current_render_endpoint(enumerator.Get(),id,&current)){
            lab_candidate=false;out<<L"Default render endpoint changed during review. Discard this report and retry.\n";return 5;
        }
        if(format_known&&supported){
            ljeq::WaveFormat actual{};bool compatible=false;
            std::wostringstream ignored;
            if(!inspect_format(ignored,current.Get(),compatible,actual,false)||!compatible||actual!=mix||
               !current_render_endpoint(enumerator.Get(),id)){
                lab_candidate=false;out<<L"Default endpoint or shared mix changed during review. Discard this report and retry.\n";return 5;
            }
        }
        if(interface_known){
            std::wstring actual;
            std::wostringstream ignored;
            bool speaker=false;
            if(!read_connected_interface(ignored,current.Get(),media_id,actual,speaker)||speaker!=result.usb_speaker||
                CompareStringOrdinal(actual.c_str(),-1,connected_interface.c_str(),-1,TRUE)!=CSTR_EQUAL||
                !current_render_endpoint(enumerator.Get(),id)){
                lab_candidate=false;out<<L"Connected MEDIA interface changed during review. Discard this report and retry.\n";return 5;
            }
        }
        // Re-read the full ordered FX evidence after slow CAPX and PnP
        // inspection, not just the endpoint ID or effect counts. Detect
        // a new competing stage, reordering, or a changed slot status.
        std::vector<ljeq::deployment::FxSlotSnapshot> final_fx;
        std::wostringstream ignored;
        const auto final_inventory=inventory(ignored,id,nullptr,&final_fx);
        if(final_inventory.complete!=fx.complete||
            !ljeq::deployment::same_fx_snapshot(fx_snapshot,final_fx)||
            protected_audio_policy()!=protection||system_effects_enabled(id)!=result.system_effects||
            (lab_candidate&&ljeq::windows::verify_native_lab_endpoint(id)!=S_OK)||
            !current_render_endpoint(enumerator.Get(),id)){
            lab_candidate=false;out<<L"FX inventory, audio protection or endpoint changed during review. Discard this report and retry.\n";return 5;
        }
        out<<L"FX slot evidence and audio protection rechecked (read-only).\n";
        out<<L"Default active render endpoint revalidated after inspection.\n";
        return code;
    };
    ComPtr<IPropertyStore> store;
    hr=ljeq::windows::open_user_profile_store(endpoint.Get(),STGM_READ,store.GetAddressOf(),&result.activation);
    report(out,L"LJ-EQ CAPX context activation",result.activation);
    if(result.activation==S_OK){
        result.capx=hr;
        report(out,L"LJ-EQ CAPX user store read",hr);
    }
    using ljeq::deployment::Decision;
    const auto decision=driver_known?fx.assess(format_known,supported,hr==S_OK&&bool(store)):Decision::inspect_failed;
    result.decision=decision;
    const wchar_t* reason=L"candidate only; no authorization";
    switch(decision){
      case Decision::inspect_failed:reason=L"incomplete driver identity/inventory/format";break;
      case Decision::unsupported_format:reason=L"unsupported mix format";break;
      case Decision::existing_effects:reason=L"existing effects require OEM coexistence review";break;
      case Decision::unprovisioned:reason=L"native effect/context not established";break;
      case Decision::candidate_only:break;
    }
    out<<L"Deployment review: "<<reason<<L"\n";
    if(hr!=S_OK||!store){
        if(hr==HRESULT_FROM_WIN32(ERROR_NOT_FOUND))
            out<<L"NOT READY: LJ-EQ CAPX "<<(result.activation==S_OK?L"user store":L"context")<<L" not found. No changes made.\n";
        else if(hr==E_ACCESSDENIED)
            out<<L"NOT READY: Windows denied access to the LJ-EQ CAPX "<<(result.activation==S_OK?L"user store":L"context")<<L". No changes made.\n";
        else out<<L"NOT READY: could not verify the LJ-EQ CAPX context or user store. No changes made.\n";
        return finish(3);
    }
    if(id.empty()||id.size()>ljeq::wire::endpoint_limit)return 2;
    std::array<char16_t,ljeq::wire::endpoint_limit> key{};
    for(std::size_t i=0;i<id.size();++i)key[i]=static_cast<char16_t>(id[i]);
    ljeq::wire::NativeProfile profile{};
    const std::u16string_view wire_id{key.data(),id.size()};
    hr= supported?ljeq::windows::startup_profile(store.Get(),wire_id,mix.rate,mix.channels,profile):
        ljeq::windows::read_profile_property(store.Get(),wire_id,profile);
    result.profile=hr;
    report(out,L"Profile read",hr);
    const bool static_valid=hr==S_OK&&supported;
    if(hr==S_OK)out<<L"Stored profile revision: "<<profile.sequence<<L"; compatible with current mix: "<<(static_valid?L"yes":L"not established")<<L"\n";
    else if(hr==S_FALSE)out<<L"Profile not configured.\n";
    else{out<<L"Profile unreadable or invalid. No changes made.\n";return finish(4);}
    // Report the exact settings the host would latch at its next format lock,
    // without mistaking persisted CAPX values for an active audio effect.
    if(static_valid){
        result.stored_room=profile.room;result.stored_bypass=profile.bypass_effects;
        out<<L"Stored effects bypass (peak protection independent): "<<(profile.bypass_effects?L"yes":L"no")<<L"\n";
        out<<L"Stored headphone mix (front/rear/room): "<<profile.room.front<<L"/"
           <<profile.room.rear<<L"/"<<profile.room.room<<L" % (playback unverified).\n";
        ljeq::windows::AdvancedProfile advanced{};
        const auto status=ljeq::windows::read_advanced_property(store.Get(),wire_id,mix.rate,advanced);
        report(out,L"Advanced profile read",status);
        if(profile.dynamic){
            unsigned active=0;
            for(const auto& band:*profile.dynamic)if(band.struct_size&&band.enabled&&band.range_db<0)++active;
            out<<L"Stored live dynamic bands: "<<active<<L" (part of the curve revision; playback unverified).\n";
        }
        if(status==S_OK){
            unsigned dynamic=0;for(const auto& band:advanced.bands)if(band.struct_size&&band.enabled&&band.range_db<0)++dynamic;
            out<<L"Stored peak protection: "<<(advanced.peak_guard?L"on":L"off")<<L" at next format lock.\n";
            if(!profile.dynamic)out<<L"Legacy dynamic bands at next format lock: "<<dynamic<<L".\n";
        }else if(status==S_FALSE)out<<L"Advanced profile not configured.\n";
        else out<<L"Advanced property invalid or inaccessible; peak protection and legacy dynamics unavailable.\n";
    }else out<<L"Advanced effects not eligible at this format lock without a valid compatible static profile.\n";
    const auto guard=ljeq::windows::verify_native_lab_endpoint(id);
    result.guard=guard;
    report(out,L"Isolated native lab endpoint guard",guard);
    store.Reset();
    if(check_edit_access&&result.eligible_for_edit_probe()){
        if(!current_render_endpoint(enumerator.Get(),id)){
            out<<L"Default output changed before the access check. Discard this report.\n";
            return 5;
        }
        result.edit=ljeq::windows::probe_profile_edit_access(endpoint.Get());
        report(out,L"LJ-EQ CAPX read/write open (no changes)",result.edit);
        if(result.edit==E_ACCESSDENIED)out<<L"Profile readable. Windows denied edit access to this process.\n";
        lab_candidate=result.edit==S_OK;
        if(lab_candidate){
            ComPtr<IPropertyStore> temp;
            result.preview=ljeq::windows::open_user_profile_store(endpoint.Get(),STGM_READWRITE,temp.GetAddressOf(),nullptr,true);
            report(out,L"Optional CAPX volatile store open (no changes)",result.preview);
        }
    }
    if(const auto code=finish(0);code!=0)return code;
    if(check_edit_access)out<<L"Isolated lab candidate: "<<(lab_candidate?L"yes (no changes; no proof of playback)":L"no (blocked)")<<L"\n";
    out<<L"No profile was written. Registration, persistence and audible processing remain unverified.\n";return 0;
}
}
HRESULT ljeq::windows::verify_native_lab_endpoint(std::wstring_view endpoint){
    try{
        const auto protection=protected_audio_policy();
        if(protection!=S_OK)return protection;
        std::wostringstream ignored;
        bool isolated=false;
        (void)inventory(ignored,endpoint,&isolated);
        if(!isolated)
            return HRESULT_FROM_WIN32(ERROR_NOT_SUPPORTED);
        return system_effects_enabled(endpoint);
    }catch(...){return E_FAIL;}
}
ljeq::windows::NativePreflightReport ljeq::windows::inspect_native_audio(bool check_edit_access){
    NativePreflightReport result;
    std::wostringstream out;
    try{result.code=inspect(out,result,check_edit_access);}
    catch(...){result.code=2;out<<L"Preflight aborted. No changes made.\n";}
    result.detail=out.str();return result;
}

int ljeq::windows::inspect_render_candidates(std::wostream& out){
    using Microsoft::WRL::ComPtr;
    const auto initialized=CoInitializeEx(nullptr,COINIT_MULTITHREADED);
    if(FAILED(initialized)){report(out,L"COM",initialized);return 2;}
    struct Apartment{~Apartment(){CoUninitialize();}} apartment;
    ComPtr<IMMDeviceEnumerator> enumerator;
    auto hr=CoCreateInstance(__uuidof(MMDeviceEnumerator),nullptr,CLSCTX_INPROC_SERVER,IID_PPV_ARGS(enumerator.GetAddressOf()));
    if(hr!=S_OK||!enumerator){report(out,L"Enumerator",hr==S_OK?E_UNEXPECTED:require_complete(hr));return 2;}
    ComPtr<IMMDeviceCollection> devices;
    hr=enumerator->EnumAudioEndpoints(eRender,DEVICE_STATE_ACTIVE,devices.GetAddressOf());
    if(hr!=S_OK||!devices){report(out,L"Render enumeration",hr==S_OK?E_UNEXPECTED:require_complete(hr));return 2;}
    UINT count=0;hr=devices->GetCount(&count);
    if(hr!=S_OK||count>256){report(out,L"Render count",hr==S_OK?E_INVALIDARG:require_complete(hr));return 2;}
    out<<L"READ-ONLY RENDER INVENTORY - NOT DEPLOYMENT APPROVAL\n";
    report(out,L"Protected audio test override check",protected_audio_policy());
    bool complete=true;
    unsigned inspected=0;
    std::vector<std::wstring> seen;
    for(UINT i=0;i<count;++i){
        ComPtr<IMMDevice> device;
        hr=devices->Item(i,device.GetAddressOf());
        if(hr!=S_OK||!device){complete=false;continue;}
        LPWSTR raw=nullptr;hr=device->GetId(&raw);
        struct Free{LPWSTR p;~Free(){CoTaskMemFree(p);}} owner{raw};
        if(hr!=S_OK||!raw||!*raw){complete=false;continue;}
        const std::wstring id(raw);
        if(std::find(seen.begin(),seen.end(),id)!=seen.end()||
            verify_startup_endpoint(device.Get(),id)!=S_OK){complete=false;continue;}
        seen.push_back(id);
        std::wostringstream detail;
        detail<<L"Endpoint: "<<id<<L"\n";
        ComPtr<IPropertyStore> properties;
        if(device->OpenPropertyStore(STGM_READ,properties.GetAddressOf())==S_OK&&properties){
            PropertyValue name;
            if(properties->GetValue(PKEY_Device_FriendlyName,&name.value)==S_OK&&
                name.value.vt==VT_LPWSTR&&name.value.pwszVal)
                detail<<L"Name: "<<name.value.pwszVal<<L"\n";
        }
        std::vector<deployment::FxSlotSnapshot> before,after;
        const auto fx=inventory(detail,id,nullptr,&before);
        WaveFormat mix{};bool supported=false;
        const bool format_known=inspect_format(detail,device.Get(),supported,mix,false);
        ComPtr<IPropertyStore> capx;
        HRESULT activation=E_PENDING;
        const auto capx_status=open_user_profile_store(device.Get(),STGM_READ,capx.GetAddressOf(),&activation);
        report(detail,L"LJ-EQ CAPX context activation",activation);
        if(activation==S_OK)report(detail,L"LJ-EQ CAPX user store read",capx_status);
        std::wostringstream ignored;
        WaveFormat final_mix{};bool final_supported=false;
        const bool final_known=inspect_format(ignored,device.Get(),final_supported,final_mix,false);
        const auto final_fx=inventory(ignored,id,nullptr,&after);
        if(verify_startup_endpoint(device.Get(),id)!=S_OK||
            final_known!=format_known||final_supported!=supported||
            (format_known&&final_mix!=mix)||fx.complete!=final_fx.complete||
            !deployment::same_fx_snapshot(before,after)){
            complete=false;out<<L"Endpoint changed during inventory; discard its row: "<<id<<L"\n";continue;
        }
        detail<<L"Default multimedia render at check: "<<(current_render_endpoint(enumerator.Get(),id)?L"yes":L"no or unavailable")<<L"\n";
        detail<<L"Mix format supported: "<<(format_known?(supported?L"yes":L"no"):L"unknown")<<L"\n";
        detail<<L"FX inventory complete: "<<(fx.complete?L"yes":L"no")<<L"\n";
        detail<<L"Independent endpoint review: "<<
            (!fx.complete||!format_known?L"insufficient evidence":
             !supported?L"unsupported mix":
             fx.native_count||fx.external_eq_count||fx.foreign?L"existing effects require review":
             L"no effects detected in inspected slots; provisioning and full review still required")<<L"\n\n";
        out<<detail.str();++inspected;
    }
    out<<L"Inspected "<<inspected<<L" of "<<count<<L" active render endpoints. No streams initialized or settings changed.\n";
    return complete?0:5;
}
