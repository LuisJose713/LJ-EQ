#include <ljeq/workspace_presets.hpp>
#include <iostream>
#include <stdexcept>
int main(){
    unsigned checks=0;
    auto check=[&](bool v){if(!v)throw std::runtime_error("workspace presets");++checks;};
    using namespace ljeq;
    for(unsigned mask=0;mask<16;++mask){
        auto v=workspace_from_mask(mask);check(valid_workspace_mask(mask));
        check(workspace_mask(v)==mask);
        WorkspaceVisibility restored{};check(decode_saved_workspace(v.encode(),restored));
        check(workspace_mask(restored)==mask);check(restored.show_meter(true));
        check(v.encode().starts_with("LJEQ-VIEW-2\n"));
        for(bool minimal:{false,true})for(bool overlay:{false,true})for(bool sidebar:{false,true})for(bool panel:{false,true}){
            v.curve_only=minimal;v.reference_overlay=overlay;v.sidebar=sidebar;v.band_panel=panel;
            const auto saved=v.encode();
            check(decode_saved_workspace(saved,restored));
            check(restored.sidebar==sidebar&&restored.band_panel==panel&&saved.starts_with("LJEQ-VIEW-4\n")==(!sidebar||!panel));
            check(workspace_mask(restored)==mask&&restored.curve_only==minimal&&restored.reference_overlay==overlay);
            for(auto preset:{workspace_minimal,workspace_balanced,workspace_professional}){
                auto next=workspace_from_mask(preset,restored);
                check(next.sidebar==sidebar&&next.band_panel==panel&&workspace_mask(next)==preset&&next.curve_only==minimal&&next.reference_overlay==overlay);
            }
        }
    }
    for(auto bad:{"LJEQ-VIEW-3\n0000\n","LJEQ-VIEW-3\n1111x0\n","LJEQ-VIEW-3\n000000\nextra"}){
        WorkspaceVisibility keep{true,false,true,false,false,true};
        const auto before=keep.encode();
        check(!decode_saved_workspace(bad,keep)&&keep.encode()==before);
    }
    for(int bad:{-1,16,100})check(!valid_workspace_mask(bad));
    for(auto raw:{"", "LJEQ-VIEW-1\n00\n", "LJEQ-VIEW-2\n0000\nextra", "LJEQ-VIEW-2\nxx00\n"}){
        auto v=workspace_from_mask(5);check(!decode_saved_workspace(raw,v));check(workspace_mask(v)==5);
    }
    check(workspace_mask(workspace_from_mask(workspace_minimal))==0);
    check(workspace_mask(workspace_from_mask(workspace_balanced))==1);
    check(workspace_mask(workspace_from_mask(workspace_professional))==15);
    std::cout<<"PASS: "<<checks<<" workspace preset checks\n";
}
