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
        check(restored.sidebar&&restored.band_panel&&restored.frequencies&&restored.gain_labels&&restored.curve_only&&restored.reference_overlay);
    }
    const auto old=ljeq::WorkspaceVisibility::decode("LJEQ-VIEW-2\n0101\n");
    check(old.sidebar&&old.band_panel&&!old.spectrum&&old.meters&&!old.frequencies&&old.gain_labels&&old.curve_only&&old.reference_overlay);
    const auto custom=ljeq::WorkspaceVisibility::decode("LJEQ-VIEW-3\n100100\n");
    check(custom.sidebar&&custom.band_panel&&custom.spectrum&&!custom.meters&&!custom.frequencies&&custom.gain_labels&&!custom.curve_only&&!custom.reference_overlay);
    const auto hidden=ljeq::WorkspaceVisibility::decode("LJEQ-VIEW-4\n11111101\n");
    check(!hidden.sidebar&&hidden.band_panel&&hidden.meters&&hidden.reference_overlay&&hidden.curve_only);
    for(auto raw:{"LJEQ-VIEW-4\n111111\n","LJEQ-VIEW-4\n1111110x\n","LJEQ-VIEW-4\n00000000\nextra","", "LJEQ-VIEW-3\n0000\n", "LJEQ-VIEW-2\n00\n", "LJEQ-VIEW-1\n0\n", "LJEQ-VIEW-1\nxx\n", "LJEQ-VIEW-2\n00x0\n", "LJEQ-VIEW-2\n0000\nextra"}){
        auto v=ljeq::WorkspaceVisibility::decode(raw);check(v.sidebar&&v.band_panel&&v.spectrum&&v.meters&&v.frequencies&&v.gain_labels);
    }
    std::cout<<"PASS: "<<checks<<" checks\n";
}
