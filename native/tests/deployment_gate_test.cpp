#include <ljeq/deployment_gate.hpp>
#include <stdexcept>
#include <iostream>
using namespace ljeq::deployment;
void check(bool b){if(!b)throw std::runtime_error("deployment preflight regression");}
int main(){
    constexpr wchar_t own[]=L"{4E3B829F-02FA-4B9D-B8E3-546623F1F96C}";
    constexpr wchar_t other[]=L"{00000000-1111-2222-3333-444444444444}";
    constexpr wchar_t mixed[]=L"{4E3B829F-02FA-4B9D-B8E3-546623F1F96C}\0{00000000-1111-2222-3333-444444444444}\0";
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
    std::cout<<"OK: existing effects preserved, unknown values block, no implicit installation authorization\n";
}
