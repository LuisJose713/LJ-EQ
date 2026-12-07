#pragma once
#include <string>
#include <string_view>
namespace ljeq {
// UI-only preferences, independent of audio profiles and engine state.
struct WorkspaceVisibility {
    bool spectrum=true, meters=true, frequencies=true, gain_labels=true;
    std::string encode() const {
        std::string raw="LJEQ-VIEW-2\n";
        for(bool value:{spectrum,meters,frequencies,gain_labels})raw+=value?'1':'0';
        raw+='\n';return raw;
    }
    static constexpr WorkspaceVisibility decode(std::string_view raw) noexcept {
        constexpr std::string_view old="LJEQ-VIEW-1\n", current="LJEQ-VIEW-2\n";
        const bool legacy=raw.starts_with(old);
        if(!legacy&&!raw.starts_with(current))return {};
        raw.remove_prefix(current.size());
        const unsigned count=legacy?2:4;
        if(raw.size()!=count+1||raw.back()!='\n')return {};
        for(unsigned i=0;i<count;++i)if(raw[i]!='0'&&raw[i]!='1')return {};
        return {raw[0]=='1',raw[1]=='1',legacy||raw[2]=='1',legacy||raw[3]=='1'};
    }
    constexpr bool show_meter(bool overload) const noexcept {return meters||overload;}
};
}
