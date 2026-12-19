#pragma once
#include <string>
#include <string_view>
namespace ljeq {
// UI-only preferences, independent of audio profiles and engine state.
struct WorkspaceVisibility {
    bool spectrum=true, meters=true, frequencies=true, gain_labels=true;
    // Independent of the four visibility bits in a preset. Keep v2 when these use
    // their defaults, so unchanged workspaces still open in older builds.
    bool curve_only=true, reference_overlay=true;
    std::string encode() const {
        const bool extended=!curve_only||!reference_overlay;
        std::string raw=extended?"LJEQ-VIEW-3\n":"LJEQ-VIEW-2\n";
        for(bool value:{spectrum,meters,frequencies,gain_labels})raw+=value?'1':'0';
        if(extended){raw+=curve_only?'1':'0';raw+=reference_overlay?'1':'0';}
        raw+='\n';return raw;
    }
    static constexpr WorkspaceVisibility decode(std::string_view raw) noexcept {
        constexpr std::string_view old="LJEQ-VIEW-1\n", current="LJEQ-VIEW-2\n";
        const bool legacy=raw.starts_with(old),extended=raw.starts_with("LJEQ-VIEW-3\n");
        if(!legacy&&!extended&&!raw.starts_with(current))return {};
        raw.remove_prefix(current.size());
        const unsigned count=legacy?2:extended?6:4;
        if(raw.size()!=count+1||raw.back()!='\n')return {};
        for(unsigned i=0;i<count;++i)if(raw[i]!='0'&&raw[i]!='1')return {};
        return {raw[0]=='1',raw[1]=='1',legacy||raw[2]=='1',legacy||raw[3]=='1',
                !extended||raw[4]=='1',!extended||raw[5]=='1'};
    }
    constexpr bool show_meter(bool overload) const noexcept {return meters||overload;}
};
}
