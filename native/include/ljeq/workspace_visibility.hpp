#pragma once
#include <string>
#include <string_view>
namespace ljeq {
// UI-only preferences, independent of audio profiles and engine state.
struct WorkspaceVisibility {
    bool spectrum=true, meters=true, frequencies=true, gain_labels=true;
    // Keep the oldest compatible encoding when saving default options.
    bool curve_only=true, reference_overlay=true, sidebar=true, band_panel=true;
    std::string encode() const {
        const bool panels=!sidebar||!band_panel;
        const bool extended=!curve_only||!reference_overlay||panels;
        std::string raw=panels?"LJEQ-VIEW-4\n":extended?"LJEQ-VIEW-3\n":"LJEQ-VIEW-2\n";
        for(bool value:{spectrum,meters,frequencies,gain_labels})raw+=value?'1':'0';
        if(extended){raw+=curve_only?'1':'0';raw+=reference_overlay?'1':'0';}
        if(panels){raw+=sidebar?'1':'0';raw+=band_panel?'1':'0';}
        raw+='\n';return raw;
    }
    static constexpr WorkspaceVisibility decode(std::string_view raw) noexcept {
        constexpr std::string_view old="LJEQ-VIEW-1\n", current="LJEQ-VIEW-2\n";
        const bool legacy=raw.starts_with(old),v4=raw.starts_with("LJEQ-VIEW-4\n");
        const bool extended=v4||raw.starts_with("LJEQ-VIEW-3\n");
        if(!legacy&&!extended&&!raw.starts_with(current))return {};
        raw.remove_prefix(current.size());
        const unsigned count=legacy?2:v4?8:extended?6:4;
        if(raw.size()!=count+1||raw.back()!='\n')return {};
        for(unsigned i=0;i<count;++i)if(raw[i]!='0'&&raw[i]!='1')return {};
        return {raw[0]=='1',raw[1]=='1',legacy||raw[2]=='1',legacy||raw[3]=='1',
                !extended||raw[4]=='1',!extended||raw[5]=='1',!v4||raw[6]=='1',!v4||raw[7]=='1'};
    }
    constexpr bool show_meter(bool overload) const noexcept {return meters||overload;}
};
}
