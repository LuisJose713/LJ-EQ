#pragma once
#include <ljeq/console_layout.hpp>
namespace ljeq {
// Coordinates in logical DIPs. The compact window has no gain strip.
struct GainStrip {int x,y,w,h;};
struct StudioGainLayout {
    GainStrip profile{},fader{},value{},section{};
    int editor_y=0;
};
inline constexpr StudioGainLayout studio_gain_layout(int width,bool compact) noexcept {
    if(compact)return {};
    const int x=width-studio_margin-270+14,y=studio_workspace_top;
    return {{},{x,y+83,136,30},{x+138,y+83,102,30},{x-4,y+61,248,59},y+132};
}
}
