#pragma once
#include <string>
#include <string_view>
#include <optional>

namespace ljeq::apo_factory {
// Exact stock Equalizer APO configuration, including the optional Studio
// managed hook. No heuristic matching of user filters or arbitrary includes.
inline constexpr std::string_view stock_root=
    "Preamp: -6 dB\nInclude: example.txt\n"
    "GraphicEQ: 25 0; 40 0; 63 0; 100 0; 160 0; 250 0; 400 0; 630 0; 1000 0; 1600 0; 2500 0; 4000 0; 6300 0; 10000 0; 16000 0";
inline constexpr std::string_view managed_both=
    "# LJ-EQ Studio output\nDevice: all\nStage: pre-mix post-mix\nInclude: LJ-EQ-Studio.txt";
inline constexpr std::string_view managed_post=
    "# LJ-EQ Studio output\nDevice: all\nStage: post-mix\nInclude: LJ-EQ-Studio.txt";
inline constexpr std::string_view managed_pre=
    "# LJ-EQ Studio pre-mix compatibility\nDevice: all\nStage: pre-mix\nInclude: LJ-EQ-Studio.txt";
inline std::string normalized(std::string_view text){
    if(text.starts_with("\xef\xbb\xbf"))text.remove_prefix(3);
    std::string result;
    while(!text.empty()){
        const auto end=text.find('\n');auto line=text.substr(0,end);
        while(!line.empty()&&(line.back()=='\r'||line.back()==' '||line.back()=='\t'))line.remove_suffix(1);
        result.append(line);result+='\n';
        if(end==text.npos)break;
        text.remove_prefix(end+1);
    }
    while(!result.empty()&&result.back()=='\n')result.pop_back();
    return result;
}
inline std::string stock_example(){
    std::string result="Filter Settings file\n\nRoom EQ V5,01\nDated: 29.02.2012 20:04:50\n\n"
        "Notes:Simple bass boost\n\nEqualiser: Generic\nNo measurement\n"
        "Filter  1: ON  PK       Fc    20,0 Hz  Gain   4,0 dB  Q  1,00\n"
        "Filter  2: ON  PK       Fc    45,0 Hz  Gain   2,0 dB  Q  1,00\n";
    for(unsigned i=3;i<=20;++i){
        result+="Filter ";if(i<10)result+=' ';
        result+=std::to_string(i)+": OFF None\n";
    }
    result.pop_back();return result;
}
inline bool stock_configuration(std::string_view root,std::string_view example){
    if(normalized(example)!=stock_example())return false;
    const auto actual=normalized(root);
    const std::string base(stock_root);
    if(actual==base)return true;
    for(const auto separator:{"\n","\n\n"}){
        if(actual==base+separator+std::string(managed_both)||
           actual==base+separator+std::string(managed_post))return true;
        for(const auto second:{"\n","\n\n"})
            if(actual==base+separator+std::string(managed_post)+second+std::string(managed_pre))return true;
    }
    return false;
}
// Preserve every byte except for the two explicitly recognized stock commands.
// The flat GraphicEQ and any Studio hook are left unchanged.
inline std::optional<std::string> neutralized(std::string_view root,std::string_view example){
    if(!stock_configuration(root,example))return std::nullopt;
    std::string next(root);
    const auto include=next.find("Include: example.txt"),preamp=next.find("Preamp: -6 dB");
    if(include==next.npos||preamp==next.npos)return std::nullopt;
    next.insert(include,"# ");next.insert(preamp,"# ");
    return next;
}
}
