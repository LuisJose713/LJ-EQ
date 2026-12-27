#include <ljeq/deployment_gate.hpp>
#include <stdexcept>
#include <iostream>
using namespace ljeq::deployment;
void check(bool b){if(!b)throw std::runtime_error("deployment preflight regression");}
int main(){
    constexpr wchar_t own[]=L"{4E3B829F-02FA-4B9D-B8E3-546623F1F96C}";
    constexpr wchar_t other[]=L"{00000000-1111-2222-3333-444444444444}";
    constexpr wchar_t mixed[]=L"{4E3B829F-02FA-4B9D-B8E3-546623F1F96C}\0{00000000-1111-2222-3333-444444444444}\0";
    const std::vector<FxSlotSnapshot> initial_fx{
        {7,SlotRead::absent,{}},{15,SlotRead::present,std::vector<wchar_t>(std::begin(mixed),std::end(mixed))}};
    check(same_fx_snapshot(initial_fx,initial_fx));
    auto observed_fx=initial_fx;
    observed_fx[0].status=SlotRead::unknown;
    check(!same_fx_snapshot(initial_fx,observed_fx));
    observed_fx=initial_fx;observed_fx[0].status=SlotRead::present;
    check(!same_fx_snapshot(initial_fx,observed_fx));
    observed_fx=initial_fx;observed_fx[1].data[1]=L'0';
    check(!same_fx_snapshot(initial_fx,observed_fx));
    observed_fx=initial_fx;std::swap(observed_fx[0],observed_fx[1]);
    check(!same_fx_snapshot(initial_fx,observed_fx));
    observed_fx=initial_fx;observed_fx.pop_back();
    check(!same_fx_snapshot(initial_fx,observed_fx));
    Inventory i;check(i.assess(true,true,true)==Decision::unprovisioned);
    i.record(SlotRead::absent);i.record(SlotRead::present,own);
    check(i.native&&!i.foreign&&i.complete&&i.effects==1);
    check(i.assess(true,true,true)==Decision::candidate_only);
    check(i.assess(true,true,false)==Decision::unprovisioned);
    check(i.assess(true,false,true)==Decision::unsupported_format);
    check(i.assess(false,true,true)==Decision::inspect_failed);
    i.record(SlotRead::present,other);check(i.assess(true,true,true)==Decision::existing_effects);
    Inventory j;j.record(SlotRead::present,mixed,true);check(j.complete&&j.native&&j.foreign&&j.effects==2);
    Inventory k;k.record(SlotRead::present,std::span(own).first(38));check(!k.complete&&!k.native&&k.assess(true,true,true)==Decision::inspect_failed);
    j.record(SlotRead::unknown);check(j.assess(true,true,true)==Decision::inspect_failed);
    Inventory dup;dup.record(SlotRead::present,own);dup.record(SlotRead::present,own);
    check(dup.native_count==2&&dup.assess(true,true,true)==Decision::inspect_failed);
    constexpr wchar_t oem[]=L"{00000000-1111-2222-3333-444444444444}\0{11111111-2222-3333-4444-555555555555}\0";
    constexpr wchar_t repeated[]=L"{00000000-1111-2222-3333-444444444444}\0{00000000-1111-2222-3333-444444444444}\0";
    constexpr wchar_t empty[]={0,0};
    constexpr wchar_t own_composite[]=L"{4E3B829F-02FA-4B9D-B8E3-546623F1F96C}\0";
    // Replay successive observations on a single endpoint. An incomplete
    // or conflicting chain must never enable two equalizers.
    auto scan=[](std::span<const wchar_t> endpoint, unsigned extra=0,
                 std::span<const wchar_t> value={}, unsigned skip=0){
        MonitoredEffects monitor;
        for(auto slot:ljeq::effects::slots){
            if(slot.id==skip)continue;
            if(slot.id==extra)monitor.record(slot,value.empty()?SlotRead::unknown:SlotRead::present,value);
            else if(slot.id==15&&!endpoint.empty())monitor.record(slot,SlotRead::present,endpoint);
            else monitor.record(slot,SlotRead::absent);
        }
        return monitor;
    };
    constexpr wchar_t pre_id[]=L"{EACD2258-FCAC-4FF4-B36D-419E924A6D79}";
    constexpr wchar_t post_id[]=L"{EC1CC9CE-FAED-4822-828A-82A81A6F018F}";
    check(scan({},5,pre_id).linked_stage()==LinkedStage::pre_mix);
    check(scan(oem,7,post_id).linked_stage()==LinkedStage::post_mix);
    check(scan(own_composite,7,post_id).linked_stage()==LinkedStage::none);
    check(scan({},5,pre_id,15).linked_stage()==LinkedStage::none);
    check(scan(oem).linked_stage()==LinkedStage::none);
    for(bool duplicate:{false,true}){
        MonitoredEffects observed;
        for(auto slot:ljeq::effects::slots){
            if(slot.id==5)observed.record(slot,SlotRead::present,pre_id);
            else if(slot.id==7||(duplicate&&slot.id==6))observed.record(slot,SlotRead::present,post_id);
            else if(slot.id==15)observed.record(slot,SlotRead::present,oem);
            else observed.record(slot,SlotRead::absent);
        }
        check(observed.linked_stage()==(duplicate?LinkedStage::none:LinkedStage::post_mix));
    }
    check(scan(own_composite).isolated());
    check(allow_external_profile(scan({}).presence()));
    check(!allow_external_profile(scan({},7).presence()));
    check(!allow_external_profile(scan({},0,{},15).presence()));
    for(const auto& observation:{scan(mixed),scan(own_composite,7,other),scan(own_composite,5,own),
            scan(own_composite,14),scan(own_composite,0,{},7),scan({},13,own_composite),
            scan({},7,own),scan(own_composite,1,std::span(own).first(38))}){
        check(observation.presence()==NativePresence::present);
        check(!observation.isolated()&&!allow_external_profile(observation.presence()));
    }
    check(scan(std::span(own_composite).first(39)).presence()==NativePresence::unknown);
    Inventory isolated;isolated.record(SlotRead::present,own_composite,true);
    check(isolated_endpoint_chain(isolated,SlotRead::absent,SlotRead::present,own_composite));
    check(!isolated_endpoint_chain(isolated,SlotRead::present,SlotRead::present,own_composite));
    check(!isolated_endpoint_chain(isolated,SlotRead::unknown,SlotRead::present,own_composite));
    check(!isolated_endpoint_chain(isolated,SlotRead::absent,SlotRead::absent,empty));
    check(!isolated_endpoint_chain(isolated,SlotRead::absent,SlotRead::present,empty));
    check(!isolated_endpoint_chain(isolated,SlotRead::absent,SlotRead::present,mixed));
    check(!isolated_endpoint_chain(isolated,SlotRead::absent,SlotRead::present,own));
    isolated.record(SlotRead::present,other);
    check(!isolated_endpoint_chain(isolated,SlotRead::absent,SlotRead::present,own_composite));
    auto plan=plan_endpoint_chain(SlotRead::absent,SlotRead::present,oem);
    check(plan.status==ChainStatus::candidate_only&&plan.original.size()==2&&plan.proposed.size()==3);
    check(plan.proposed[0]==plan.original[0]&&plan.proposed[1]==plan.original[1]&&Inventory::is_native(plan.proposed[2]));
    check(can_restore_chain(plan,plan.proposed));
    auto changed=plan.proposed;std::swap(changed[0],changed[1]);check(!can_restore_chain(plan,changed));
    changed=plan.proposed;changed.pop_back();check(!can_restore_chain(plan,changed));
    changed=plan.proposed;changed.emplace_back(other);check(!can_restore_chain(plan,changed));
    check(plan_endpoint_chain(SlotRead::present,SlotRead::present,oem).status==ChainStatus::ambiguous);
    check(plan_endpoint_chain(SlotRead::unknown,SlotRead::present,oem).status==ChainStatus::unknown);
    check(plan_endpoint_chain(SlotRead::absent,SlotRead::absent,{}).status==ChainStatus::unknown);
    check(plan_endpoint_chain(SlotRead::absent,SlotRead::present,oem,1).status==ChainStatus::ambiguous);
    check(plan_endpoint_chain(SlotRead::absent,SlotRead::present,mixed).status==ChainStatus::already_present);
    check(plan_endpoint_chain(SlotRead::absent,SlotRead::present,repeated).status==ChainStatus::ambiguous);
    check(plan_endpoint_chain(SlotRead::absent,SlotRead::present,std::span(oem).first(std::size(oem)-1)).status==ChainStatus::malformed);
    check(plan_endpoint_chain(SlotRead::absent,SlotRead::present,empty).status==ChainStatus::candidate_only);
    constexpr wchar_t external[]=L"{EC1CC9CE-FAED-4822-828A-82A81A6F018F}";
    constexpr wchar_t external_pre[]=L"{eacd2258-fcac-4ff4-b36d-419e924a6d79}";
    Inventory existing;existing.record(SlotRead::present,external);existing.record(SlotRead::present,external_pre);
    check(existing.external_eq_count==2&&existing.foreign&&!existing.native);
    HandoffEvidence evidence{true,true,true,true,true,true,true};
    check(preferred_engine(existing,evidence)==Preference::preserve_current);
    existing.record(SlotRead::present,own);
    check(preferred_engine(existing,evidence)==Preference::review_conflict);
    Inventory verified;verified.record(SlotRead::present,own);verified.record(SlotRead::present,other);
    check(verified.external_eq_count==0&&preferred_engine(verified,evidence)==Preference::ready_to_select_native);
    evidence.competing_eq_neutralized=false;check(preferred_engine(verified,evidence)==Preference::review_conflict);
    evidence.competing_eq_neutralized=true;
    for(auto member:{&HandoffEvidence::endpoint_verified,&HandoffEvidence::format_supported,&HandoffEvidence::signed_package,
        &HandoffEvidence::oem_preserved,&HandoffEvidence::rollback_verified,&HandoffEvidence::native_processing_verified}){
        evidence.*member=false;check(preferred_engine(verified,evidence)==Preference::preserve_current);evidence.*member=true;
    }
    verified.record(SlotRead::unknown);check(preferred_engine(verified,evidence)==Preference::preserve_current);
    check(!allow_external_profile(NativePresence::unknown));
    check(!allow_external_profile(NativePresence::present));
    check(allow_external_profile(NativePresence::absent_in_inspected_slots));
    for(auto presence:{NativePresence::unknown,NativePresence::present,NativePresence::absent_in_inspected_slots})
        for(bool usable:{false,true})for(bool same:{false,true}){
            const auto result=external_profile_action(presence,usable,same);
            check((result==ExternalProfileAction::apply)==(presence==NativePresence::absent_in_inspected_slots&&usable&&same));
        }
    const auto stereo=output_format(48000,2);
    check(stereo.supported()&&stereo.channels==2&&stereo.graph_rate==48000);
    for(auto rate:{0u,32000u,44099u,192001u})for(auto channels:{0u,1u,2u,6u}){
        const auto lost=output_format(rate,channels);
        check(!lost.supported()&&lost.channels==0&&lost.graph_rate==48000);
        // Restoring the same 48 kHz endpoint must trigger a new submission.
        check(lost.channels!=stereo.channels);
    }
    for(auto rate:{44100u,48000u,96000u,192000u})for(auto channels:{0u,1u,2u,3u,6u,8u}){
        const auto format=output_format(rate,channels);
        check(format.supported()==(channels==1||channels==2));
        if(format.supported())check(format.graph_rate==rate&&format.channels==channels);
    }
    check(audition_format(48000,2,48000,2,true));
    check(audition_format(44100,1,44100,1,false));
    check(!audition_format(44100,1,44100,1,true));
    check(!audition_format(96000,2,48000,2,false));
    check(!audition_format(48000,1,48000,2,false));
    check(!audition_format(48000,0,48000,0,false));
    check(!audition_format(32000,2,32000,2,false));
    RuntimeEvidence runtime{};
    check(runtime_engine(runtime)==RuntimeEngine::passthrough);
    runtime.external_usable=true;runtime.native_neutral_or_absent=true;
    check(runtime_engine(runtime)==RuntimeEngine::external);
    runtime.native_authorized=true;
    check(runtime_engine(runtime)==RuntimeEngine::external);
    runtime.native_processing_current=true;
    check(runtime_engine(runtime)==RuntimeEngine::native);
    runtime.native_fault=true;
    check(runtime_engine(runtime)==RuntimeEngine::external);
    runtime.native_neutral_or_absent=false;
    check(runtime_engine(runtime)==RuntimeEngine::passthrough);
    runtime.native_neutral_or_absent=true;runtime.external_usable=false;
    check(runtime_engine(runtime)==RuntimeEngine::passthrough);
    runtime.native_fault=false;runtime.native_authorized=false;
    check(runtime_engine(runtime)==RuntimeEngine::passthrough);
    // Native-first selection and explanatory fallback. Exercise every
    // combination, including contradictory presence/neutrality evidence.
    for(auto presence:{NativePresence::unknown,NativePresence::absent_in_inspected_slots,NativePresence::present})
        for(unsigned mask=0;mask<32;++mask){
            RuntimeEvidence e{bool(mask&1),bool(mask&2),bool(mask&4),bool(mask&8),bool(mask&16)};
            const auto result=runtime_selection(e,presence);
            const bool native=presence==NativePresence::present&&e.native_authorized&&e.native_processing_current&&!e.native_fault;
            const bool external=presence==NativePresence::absent_in_inspected_slots&&e.external_usable&&e.native_neutral_or_absent;
            check(result.engine==(native?RuntimeEngine::native:external?RuntimeEngine::external:RuntimeEngine::passthrough));
            check((result.reason==NativeUnavailable::none)==native);
            if(result.engine==RuntimeEngine::external)
                check(external_profile_action(presence,true,true)==ExternalProfileAction::apply);
            if(result.engine==RuntimeEngine::native)
                check(external_profile_action(presence,true,true)==ExternalProfileAction::neutralize);
            if(presence==NativePresence::unknown)check(result.reason==NativeUnavailable::inventory_unknown);
        }
    check(runtime_selection({false,false,false,true,true},NativePresence::absent_in_inspected_slots).reason==NativeUnavailable::not_registered);
    check(runtime_selection({true,false,true,true,false},NativePresence::present).reason==NativeUnavailable::fault);
    check(runtime_selection({false,false,false,true,false},NativePresence::present).reason==NativeUnavailable::not_authorized);
    check(runtime_selection({true,false,false,true,false},NativePresence::present).reason==NativeUnavailable::processing_unverified);
    // Recovery may not resume on an unknown/present native chain,
    // a stale output, an outstanding writer or absent user consent.
    for(auto current:{NativePresence::unknown,NativePresence::absent_in_inspected_slots,NativePresence::present})
        for(auto fresh:{NativePresence::unknown,NativePresence::absent_in_inspected_slots,NativePresence::present})
            for(unsigned mask=0;mask<32;++mask)
                check(resume_external_after_native_failure(bool(mask&1),bool(mask&2),bool(mask&4),
                    bool(mask&8),current,fresh,bool(mask&16))==
                    (mask==31&&allow_external_profile(current)&&allow_external_profile(fresh)));
    std::cout<<"OK: existing effects preserved, unknown values block, no implicit installation authorization\n";
}
