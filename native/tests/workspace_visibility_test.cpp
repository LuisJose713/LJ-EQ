#include <ljeq/workspace_visibility.hpp>
#include <iostream>
#include <stdexcept>
int main(){
    unsigned checks=0;
    auto check=[&](bool value){if(!value)throw std::runtime_error("workspace visibility");++checks;};
    for(bool s:{false,true})for(bool m:{false,true})for(bool f:{false,true})for(bool g:{false,true}){
        ljeq::WorkspaceVisibility v{s,m,f,g};
        auto restored=ljeq::WorkspaceVisibility::decode(v.encode());
        check(restored.spectrum==s);check(restored.meters==m);
        check(restored.frequencies==f);check(restored.gain_labels==g);
        check(restored.show_meter(false)==m);check(restored.show_meter(true));
    }
    for(bool s:{false,true})for(bool m:{false,true}){
        std::string old="LJEQ-VIEW-1\n";old+=s?'1':'0';old+=m?'1':'0';old+='\n';
        auto restored=ljeq::WorkspaceVisibility::decode(old);
        check(restored.spectrum==s);check(restored.meters==m);
        check(restored.frequencies&&restored.gain_labels);
    }
    for(auto raw:{"", "LJEQ-VIEW-3\n0000\n", "LJEQ-VIEW-2\n00\n", "LJEQ-VIEW-1\n0\n", "LJEQ-VIEW-1\nxx\n", "LJEQ-VIEW-2\n00x0\n", "LJEQ-VIEW-2\n0000\nextra"}){
        auto v=ljeq::WorkspaceVisibility::decode(raw);check(v.spectrum&&v.meters&&v.frequencies&&v.gain_labels);
    }
    std::cout<<"PASS: "<<checks<<" checks\n";
}
