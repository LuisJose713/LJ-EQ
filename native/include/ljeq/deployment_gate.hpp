#pragma once
#include <ljeq/effect_registry.hpp>
#include <algorithm>
#include <string>
#include <vector>
namespace ljeq::deployment {
// A read-only inventory, NOT authorization to install. Even an empty legacy
// inventory does not rule out CAPX/OEM effects elsewhere in the driver package.
enum class SlotRead { absent, present, unknown };
// Exact ordered read-only evidence, including absent versus empty slots.
// Identical snapshots reduce stale review risk but do not establish
// an atomic transaction or authorize any change to the endpoint.
struct FxSlotSnapshot {
    unsigned id=0;
    SlotRead status=SlotRead::unknown;
    std::vector<wchar_t> data;
    bool operator==(const FxSlotSnapshot&)const=default;
};
inline bool same_fx_snapshot(std::span<const FxSlotSnapshot> before,
                             std::span<const FxSlotSnapshot> after) noexcept {
    return before.size()==after.size()&&std::equal(before.begin(),before.end(),after.begin());
}
enum class Decision { inspect_failed, unsupported_format, existing_effects, unprovisioned, candidate_only };
struct Inventory {
    bool complete=true,native=false,foreign=false;
    unsigned effects=0,native_count=0,external_eq_count=0;
    static constexpr std::wstring_view system_clsid=L"{4e3b829f-02fa-4b9d-b8e3-546623f1f96c}";
    static constexpr wchar_t lower(wchar_t c) noexcept{return c>=L'A'&&c<=L'F'?c+L'a'-L'A':c;}
    static bool is_native(std::wstring_view id) noexcept {
        if(id.size()!=system_clsid.size())return false;
        for(std::size_t i=0;i<id.size();++i)if(lower(id[i])!=system_clsid[i])return false;
        return true;
    }
    // Known Equalizer APO class IDs; identification is not proof that the
    // DLL is installed, trusted or actually executing.
    static bool is_external_eq(std::wstring_view id) noexcept {
        constexpr std::wstring_view known[]={L"{eacd2258-fcac-4ff4-b36d-419e924a6d79}",L"{ec1cc9ce-faed-4822-828a-82a81a6f018f}"};
        for(auto candidate:known){
            if(id.size()!=candidate.size())continue;
            bool match=true;
            for(std::size_t i=0;i<id.size();++i)if(lower(id[i])!=candidate[i]){match=false;break;}
            if(match)return true;
        }
        return false;
    }
    void record(SlotRead status,std::span<const wchar_t> data={},bool composite=false) noexcept {
        if(status==SlotRead::absent)return;
        if(status==SlotRead::unknown||!ljeq::effects::for_each(data,composite,[&](std::wstring_view id){
            ++effects;if(is_native(id)){native=true;++native_count;}else {foreign=true;if(is_external_eq(id))++external_eq_count;}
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
// The isolated EFX lab must have exactly one native effect in the expected
// composite endpoint slot, not merely a native CLSID somewhere in the inventory.
inline bool isolated_endpoint_chain(const Inventory& i,SlotRead legacy,SlotRead composite,
                                    std::span<const wchar_t> data) noexcept {
    if(!i.complete||!i.native||i.native_count!=1||i.effects!=1||i.foreign||i.external_eq_count||
       legacy!=SlotRead::absent||composite!=SlotRead::present||data.size()>4096)return false;
    unsigned count=0;bool own=false;
    return effects::for_each(data,true,[&](std::wstring_view id){++count;own=Inventory::is_native(id);})&&count==1&&own;
}
// Before a hypothetical rollback, compare the entire current ordered chain.
// Never roll back over a third party's later configuration changes.
inline bool can_restore_chain(const ChainPlan& plan,std::span<const std::wstring> current) noexcept {
    return plan.status==ChainStatus::candidate_only&&current.size()==plan.proposed.size()&&
        std::equal(current.begin(),current.end(),plan.proposed.begin(),
                   [](const auto& a,const auto& b){return same_id(a,b);});
}
}

// Installer handoff policy, intentionally separate from registry planning.
// "Preferred" is LJ-EQ's route choice, not a Windows global default setting.
namespace ljeq::deployment {
enum class Preference { preserve_current, review_conflict, ready_to_select_native };
struct HandoffEvidence {
    bool endpoint_verified=false,format_supported=false,signed_package=false;
    bool oem_preserved=false,rollback_verified=false,native_processing_verified=false;
    bool competing_eq_neutralized=false;
};
inline Preference preferred_engine(const Inventory& i,const HandoffEvidence& e) noexcept {
    if(!i.complete||i.native_count!=1||!e.endpoint_verified||!e.format_supported||
       !e.signed_package||!e.oem_preserved||!e.rollback_verified||!e.native_processing_verified)
        return Preference::preserve_current;
    // An unclassified effect is not permission to disable it. A confirmed
    // competing EQ must be neutralized using its supported controls, with
    // authorization and backup; preserving mandatory OEM stages is required.
    if(i.external_eq_count||!e.competing_eq_neutralized)return Preference::review_conflict;
    return Preference::ready_to_select_native;
}

// Runtime selection is separate from installation. A stored profile or a
// detected CLSID is not a health check. Only an explicitly authorized,
// verified and currently healthy native route may outrank external EQ.
// A native fault never authorizes changing OEM registrations or enabling
// effects; the existing external route must already be usable.
enum class NativePresence { unknown, absent_in_inspected_slots, present };
// The monitor already reads every FX slot. Keep the evidence needed to
// revoke an isolated trial even when the device ID and mix do not change.
// Presence alone still blocks external EQ, including on mixed chains.
enum class LinkedStage { none, pre_mix, post_mix };
class MonitoredEffects {
    Inventory inventory;
    unsigned pre=0,post=0;
    std::size_t next=0;
    SlotRead legacy=SlotRead::unknown,composite=SlotRead::unknown;
    std::array<wchar_t,Inventory::system_clsid.size()+2> chain{};
public:
    void record(effects::Slot slot,SlotRead status,std::span<const wchar_t> data={}) noexcept {
        if(next>=effects::slots.size()||effects::slots[next].id!=slot.id||
           effects::slots[next].composite!=slot.composite)inventory.complete=false;
        ++next;
        const auto before=inventory.external_eq_count;
        inventory.record(status,data,slot.composite);
        (slot.post_mix?post:pre)+=inventory.external_eq_count-before;
        if(slot.id==7)legacy=status;
        if(slot.id==15){
            composite=status;
            if(status==SlotRead::present&&data.size()==chain.size())
                std::copy(data.begin(),data.end(),chain.begin());
        }
    }
    NativePresence presence() const noexcept {
        if(inventory.native)return NativePresence::present;
        return next==effects::slots.size()&&inventory.complete?
            NativePresence::absent_in_inspected_slots:NativePresence::unknown;
    }
    // Both stages may be installed on the same output. Publish to just
    // one of them. An incomplete or duplicated chain is not a binding.
    LinkedStage linked_stage() const noexcept {
        if(presence()!=NativePresence::absent_in_inspected_slots||pre>1||post>1)return LinkedStage::none;
        return post?LinkedStage::post_mix:pre?LinkedStage::pre_mix:LinkedStage::none;
    }
    bool isolated() const noexcept {
        return next==effects::slots.size()&&isolated_endpoint_chain(inventory,legacy,composite,chain);
    }
};
inline bool allow_external_profile(NativePresence presence) noexcept {
    return presence==NativePresence::absent_in_inspected_slots;
}
struct OutputFormat {
    unsigned graph_rate, channels;
    constexpr bool supported() const noexcept {return channels!=0;}
};
// A fallback rate is for drawing only. An unknown clock must never compare
// equal to a verified 48 kHz stereo binding, even on the same device.
constexpr OutputFormat output_format(unsigned rate,unsigned channels) noexcept {
    if(rate<44100||rate>192000||(channels!=1&&channels!=2))return {48000,0};
    return {rate,channels};
}
// Temporary audition must expire on a device/format change or a change
// in effects, even if Windows keeps the same endpoint identifier.
constexpr bool audition_format(unsigned rate,unsigned channels,unsigned bound_rate,
                               unsigned bound_channels,bool split) noexcept {
    return output_format(rate,channels).supported()&&rate==bound_rate&&channels==bound_channels&&
        (!split||channels==2);
}
// A usable physical endpoint and a matching, current editor binding are
// required before publishing a non-neutral external profile.
enum class ExternalProfileAction { neutralize, apply };
inline ExternalProfileAction external_profile_action(NativePresence presence,bool usable,bool same_binding) noexcept {
    return allow_external_profile(presence)&&usable&&same_binding?
        ExternalProfileAction::apply:ExternalProfileAction::neutralize;
}
enum class RuntimeEngine { passthrough, external, native };
struct RuntimeEvidence {
    bool native_authorized=false;
    bool native_processing_current=false;
    bool native_fault=false;
    bool external_usable=false;
    bool native_neutral_or_absent=false;
};
enum class NativeUnavailable { none, not_registered, inventory_unknown, not_authorized, fault, processing_unverified };
struct RuntimeSelection {
    RuntimeEngine engine;
    NativeUnavailable reason;
};
inline RuntimeSelection runtime_selection(const RuntimeEvidence& e,NativePresence presence) noexcept {
    // Unknown registration is not proof of absence, even when a caller
    // supplies inconsistent neutral/absent evidence. A verified healthy
    // native route also needs current evidence that its effect is present.
    if(presence==NativePresence::present&&e.native_authorized&&e.native_processing_current&&!e.native_fault)
        return {RuntimeEngine::native,NativeUnavailable::none};
    const auto reason=presence==NativePresence::unknown?NativeUnavailable::inventory_unknown:
        e.native_fault?NativeUnavailable::fault:
        presence==NativePresence::absent_in_inspected_slots?NativeUnavailable::not_registered:
        !e.native_authorized?NativeUnavailable::not_authorized:NativeUnavailable::processing_unverified;
    // A stale neutral flag cannot override a current registration. Match the
    // external profile writer and the recovery gate on every output change.
    const bool safe_external=e.external_usable&&e.native_neutral_or_absent&&allow_external_profile(presence);
    return {safe_external?RuntimeEngine::external:RuntimeEngine::passthrough,reason};
}
inline RuntimeEngine runtime_engine(const RuntimeEvidence& e) noexcept {
    // Retain the original evidence-only interface for existing callers.
    if(e.native_authorized&&e.native_processing_current&&!e.native_fault)return RuntimeEngine::native;
    if(e.external_usable&&e.native_neutral_or_absent)return RuntimeEngine::external;
    return RuntimeEngine::passthrough;
}
// A user-authorized Studio trial may resume the already linked external
// route only after the native writer is quiescent and the current physical
// output independently reports absence. This does not neutralize a live
// native effect, alter registration or authorize a new installation.
inline bool resume_external_after_native_failure(bool consent,bool fault,bool worker_stopped,
    bool same_current_output,NativePresence current,NativePresence rechecked,bool external_eligible) noexcept {
    return consent&&fault&&worker_stopped&&same_current_output&&external_eligible&&
        allow_external_profile(current)&&allow_external_profile(rechecked);
}
// Stable user-facing reason codes, independent of translated UI text.
inline const wchar_t* native_unavailable_text(NativeUnavailable r) noexcept {
    switch(r){
    case NativeUnavailable::none:return L"LJ-EQ Native";
    case NativeUnavailable::not_registered:return L"LJ-EQ Native no registrado";
    case NativeUnavailable::inventory_unknown:return L"LJ-EQ Native: inventario sin confirmar";
    case NativeUnavailable::not_authorized:return L"LJ-EQ Native: activación no autorizada";
    case NativeUnavailable::fault:return L"LJ-EQ Native: error de control";
    case NativeUnavailable::processing_unverified:return L"LJ-EQ Native: procesamiento sin verificar";
    }
    return L"LJ-EQ Native no disponible";
}
}
