#pragma once
#include <algorithm>
#include <cstdint>
#include <string>
#include <string_view>
#include <vector>

namespace ljeq::outputs {
enum class Kind { unknown, speakers, phones, headset, display, line, digital, remote, virtual_device };
enum class Connection { other, usb, bluetooth };
enum class Activity { unavailable, idle, muted, session, signal };
struct Device {
    std::wstring id,name;
    Kind kind=Kind::unknown;
    Connection connection=Connection::other;
    Activity activity=Activity::unavailable;
    bool muted_idle=false;
    bool operator==(const Device&) const=default;
};
struct Inventory {
    std::vector<Device> devices;
    std::wstring primary,selected;
    bool partial=false;
    const Device* find(std::wstring_view id) const noexcept {
        if(!id.empty())for(const auto& d:devices)if(d.id==id)return &d;
        return nullptr;
    }
    // Process loopback spans render endpoints. While playback selection is
    // settling or another output may contribute, it cannot represent this IN.
    bool isolates_input(std::wstring_view id) const noexcept {
        if(partial||selected!=id||!find(id))return false;
        for(const auto& d:devices){
            if(d.id==id||d.activity==Activity::idle)continue;
            if(d.activity==Activity::muted&&d.muted_idle)continue;
            return false;
        }
        return true;
    }
    bool operator==(const Inventory&) const=default;
};

// Windows reports some USB headsets as speakers. Friendly names are only
// display hints. Selection and profile binding always use the endpoint ID.
inline Kind describe_kind(Kind driver,std::wstring_view lower,Connection bus){
    if(driver==Kind::unknown||(driver==Kind::speakers&&bus!=Connection::other)){
        for(auto hint:{L"headset",L"diadema"})if(lower.find(hint)!=lower.npos)return Kind::headset;
        for(auto hint:{L"headphone",L"earbud",L"earphone",L"audífono",L"audifono",L"auricular"})
            if(lower.find(hint)!=lower.npos)return Kind::phones;
    }
    if(driver==Kind::unknown){
        for(auto hint:{L"altavoces",L"parlantes",L"speakers"})
            if(lower.find(hint)!=lower.npos)return Kind::speakers;
    }
    return driver;
}
inline const wchar_t* kind_name(Kind kind) noexcept {
    switch(kind){
    case Kind::speakers:return L"Altavoces";
    case Kind::phones:return L"Audífonos";
    case Kind::headset:return L"Diadema";
    case Kind::display:return L"HDMI / DisplayPort";
    case Kind::line:return L"Línea";
    case Kind::digital:return L"Digital";
    case Kind::remote:return L"Remota";
    case Kind::virtual_device:return L"Virtual";
    default:return L"Salida";
    }
}
inline const wchar_t* activity_name(Activity activity) noexcept {
    switch(activity){
    case Activity::signal:return L"Con señal";
    case Activity::session:return L"Sesión activa";
    case Activity::muted:return L"Silenciada";
    case Activity::idle:return L"Disponible";
    default:return L"Sin medición";
    }
}
inline std::wstring category(const Device& d){
    std::wstring label=kind_name(d.kind);
    if(d.connection==Connection::bluetooth)label+=L" Bluetooth";
    if(d.connection==Connection::usb)label+=L" USB";
    return label;
}
inline std::wstring compact_name(const Device& d){
    if(d.kind==Kind::unknown&&d.connection==Connection::other)return d.name;
    // Common Windows labels look like "Speakers (Device model)". Keep
    // arbitrary user labels intact, even when they contain parentheses.
    auto model=std::wstring_view(d.name);
    for(auto prefix:{L"Altavoces (",L"Speakers (",L"Headphones (",L"Auriculares (",L"Audífonos (",L"Headset ("}){
        if(model.starts_with(prefix)&&model.ends_with(L")")){
            model.remove_prefix(std::wstring_view(prefix).size());model.remove_suffix(1);break;
        }
    }
    auto label=category(d);
    if(!model.empty()&&model!=label){label+=L" · ";label+=model;}
    return label;
}
inline std::wstring summary(const Inventory& list,std::wstring_view monitor={}){
    std::wstring text=L"Salidas disponibles ("+std::to_wstring(list.devices.size())+L")";
    if(list.devices.empty())text+=list.partial?L"\nWindows no pudo enumerar las salidas.":L"\nNo hay salidas conectadas y habilitadas.";
    for(const auto& d:list.devices){
        text+=L"\n"+category(d)+L" · "+d.name+L" — "+activity_name(d.activity);
        if(d.id==list.primary)text+=L" · Predeterminada";
        if(d.id==monitor)text+=L" · Monitor de Studio";
    }
    if(list.partial&&!list.devices.empty())text+=L"\nAlguna salida no respondió. Se muestran las disponibles.";
    return text;
}

// Prefer measured playback. A live session is weaker evidence and is used
// only on endpoints without a meter. A quiet device never wins by its name.
inline const Device* preferred(const Inventory& list,std::wstring_view current={}){
    const Device* best=nullptr;
    const auto rank=[&](const Device& d){
        const int level=d.activity==Activity::signal?2:d.activity==Activity::session?1:0;
        return level*4+(d.id==list.primary?2:0)+(d.id==current?1:0);
    };
    for(const auto& d:list.devices){
        if(d.id.empty())continue;
        if(!best||rank(d)>rank(*best)||(rank(d)==rank(*best)&&d.id<best->id))best=&d;
    }
    // No default, signal or session means there's no evidence for choosing
    // one of several idle outputs. Still report every available endpoint.
    if(best&&list.primary!=best->id&&list.devices.size()>1&&rank(*best)<4)return nullptr;
    return best;
}
class FollowPlayback {
    std::wstring current,pending,previous_default;
    std::uint64_t since=0;
public:
    // Avoid jumping between devices for notification sounds and brief
    // pauses. Losing a device or changing the OS default is immediate.
    void update(Inventory& list,std::uint64_t now){
        const auto next=preferred(list,current);
        const auto prior=list.find(current);
        if(!next||!prior||previous_default!=list.primary||next->id==current||prior->activity==Activity::muted){
            current=next?next->id:std::wstring{};pending.clear();
        }else{
            if(pending!=next->id){pending=next->id;since=now;}
            const auto delay=next->activity==Activity::signal||next->activity==Activity::session?400u:1800u;
            if(now>=since&&now-since>=delay){current=pending;pending.clear();}
        }
        previous_default=list.primary;
        list.selected=current;
    }
};
}
