#pragma once
#include <ljeq/effect_registry.hpp>
namespace ljeq::deployment {
// A read-only inventory, NOT authorization to install. Even an empty legacy
// inventory does not rule out CAPX/OEM effects elsewhere in the driver package.
enum class SlotRead { absent, present, unknown };
enum class Decision { inspect_failed, unsupported_format, existing_effects, unprovisioned, candidate_only };
struct Inventory {
    bool complete=true,native=false,foreign=false;
    unsigned effects=0;
    static constexpr std::wstring_view system_clsid=L"{4e3b829f-02fa-4b9d-b8e3-546623f1f96c}";
    static constexpr wchar_t lower(wchar_t c) noexcept{return c>=L'A'&&c<=L'F'?c+L'a'-L'A':c;}
    static bool is_native(std::wstring_view id) noexcept {
        if(id.size()!=system_clsid.size())return false;
        for(std::size_t i=0;i<id.size();++i)if(lower(id[i])!=system_clsid[i])return false;
        return true;
    }
    void record(SlotRead status,std::span<const wchar_t> data={},bool composite=false) noexcept {
        if(status==SlotRead::absent)return;
        if(status==SlotRead::unknown||!ljeq::effects::for_each(data,composite,[&](std::wstring_view id){
            ++effects;if(is_native(id))native=true;else foreign=true;
        }))complete=false;
    }
    Decision assess(bool format_known,bool supported,bool store_readable)const noexcept {
        if(!complete||!format_known)return Decision::inspect_failed;
        if(!supported)return Decision::unsupported_format;
        if(foreign)return Decision::existing_effects;
        if(!store_readable||!native)return Decision::unprovisioned;
        return Decision::candidate_only; // no proof of installation, signature or physical playback
    }
};
}
