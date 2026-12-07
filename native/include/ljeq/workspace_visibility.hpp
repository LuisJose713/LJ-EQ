#pragma once
#include <string_view>
namespace ljeq {
// UI-only preferences, independent of audio profiles and engine state.
struct WorkspaceVisibility {
    bool spectrum=true, meters=true;
    constexpr std::string_view encode() const noexcept {
        if(spectrum)return meters?"LJEQ-VIEW-1\n11\n":"LJEQ-VIEW-1\n10\n";
        return meters?"LJEQ-VIEW-1\n01\n":"LJEQ-VIEW-1\n00\n";
    }
    static constexpr WorkspaceVisibility decode(std::string_view raw) noexcept {
        if(raw=="LJEQ-VIEW-1\n10\n")return {true,false};
        if(raw=="LJEQ-VIEW-1\n01\n")return {false,true};
        if(raw=="LJEQ-VIEW-1\n00\n")return {false,false};
        return {}; // Default to the existing visible layout on missing/unknown data.
    }
    constexpr bool show_meter(bool overload) const noexcept {return meters||overload;}
};
}
