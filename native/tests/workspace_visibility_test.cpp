#include <ljeq/workspace_visibility.hpp>
#include <iostream>
#include <stdexcept>
int main(){
    unsigned checks=0;
    auto check=[&](bool value){if(!value)throw std::runtime_error("workspace visibility");++checks;};
    for(bool s:{false,true})for(bool m:{false,true}){
        ljeq::WorkspaceVisibility v{s,m};
        auto restored=ljeq::WorkspaceVisibility::decode(v.encode());
        check(restored.spectrum==s);check(restored.meters==m);
        check(restored.show_meter(false)==m);check(restored.show_meter(true));
    }
    for(auto raw:{"", "LJEQ-VIEW-2\n00\n", "LJEQ-VIEW-1\n0\n", "LJEQ-VIEW-1\nxx\n", "LJEQ-VIEW-1\n00\nextra"}){
        auto v=ljeq::WorkspaceVisibility::decode(raw);check(v.spectrum&&v.meters);
    }
    std::cout<<"PASS: "<<checks<<" checks\n";
}
