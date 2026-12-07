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
