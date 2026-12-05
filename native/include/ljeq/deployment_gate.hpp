#pragma once
#include <ljeq/effect_registry.hpp>
#include <algorithm>
#include <string>
#include <vector>
namespace ljeq::deployment {
// A read-only inventory, NOT authorization to install. Even an empty legacy
// inventory does not rule out CAPX/OEM effects elsewhere in the driver package.
enum class SlotRead { absent, present, unknown };
enum class Decision { inspect_failed, unsupported_format, existing_effects, unprovisioned, candidate_only };
struct Inventory {
    bool complete=true,native=false,foreign=false;
    unsigned effects=0,native_count=0;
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
            ++effects;if(is_native(id)){native=true;++native_count;}else foreign=true;
        }))complete=false;
    }
    Decision assess(bool format_known,bool supported,bool store_readable)const noexcept {
        if(!complete||!format_known||native_count>1)return Decision::inspect_failed;
        if(!supported)return Decision::unsupported_format;
        if(foreign)return Decision::existing_effects;
        if(!store_readable||!native)return Decision::unprovisioned;
        return Decision::candidate_only; // no proof of installation, signature or physical playback
    }
};
}

// A pure data-only EFX append/rollback model. Not an INF generator or a
// registry writer. A candidate is meaningful only for a known composite
// endpoint list; CAPX applicability and OEM approval are independent gates.
namespace ljeq::deployment {
enum class ChainStatus { unknown, malformed, ambiguous, already_present, candidate_only };
struct ChainPlan {
    ChainStatus status=ChainStatus::unknown;
    std::vector<std::wstring> original,proposed;
};
inline bool same_id(std::wstring_view a,std::wstring_view b) noexcept {
    if(a.size()!=b.size())return false;
    for(std::size_t i=0;i<a.size();++i)if(Inventory::lower(a[i])!=Inventory::lower(b[i]))return false;
    return true;
}
inline ChainPlan plan_endpoint_chain(SlotRead legacy,SlotRead composite,std::span<const wchar_t> data,
                                     unsigned native_elsewhere=0){
    ChainPlan plan;
    if(legacy==SlotRead::unknown||composite!=SlotRead::present)return plan;
    if(legacy==SlotRead::present||native_elsewhere){plan.status=ChainStatus::ambiguous;return plan;}
    if(data.size()>4096||!effects::valid_list(data,true)){plan.status=ChainStatus::malformed;return plan;}
    bool duplicate=false;
    effects::for_each(data,true,[&](std::wstring_view id){
        duplicate|=std::any_of(plan.original.begin(),plan.original.end(),[&](const auto& old){return same_id(old,id);});
        plan.original.emplace_back(id);
    });
    if(duplicate){plan.status=ChainStatus::ambiguous;return plan;}
    if(std::any_of(plan.original.begin(),plan.original.end(),Inventory::is_native)){
        plan.status=ChainStatus::already_present;return plan;
    }
    if(data.size()+39>4096){plan.status=ChainStatus::malformed;return plan;}
    plan.proposed=plan.original;
    plan.proposed.emplace_back(Inventory::system_clsid);
    plan.status=ChainStatus::candidate_only;
    return plan;
}
// Before a hypothetical rollback, compare the entire current ordered chain.
// Never roll back over a third party's later configuration changes.
inline bool can_restore_chain(const ChainPlan& plan,std::span<const std::wstring> current) noexcept {
    return plan.status==ChainStatus::candidate_only&&current.size()==plan.proposed.size()&&
        std::equal(current.begin(),current.end(),plan.proposed.begin(),
                   [](const auto& a,const auto& b){return same_id(a,b);});
}
}
