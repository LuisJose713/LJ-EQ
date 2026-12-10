#pragma once
#include <ljeq/console_layout.hpp>
namespace ljeq {
// Coordinates in logical DIPs. The first row is the persistent gain strip.
struct GainStrip {int x,y,w,h;};
struct StudioGainLayout {
    GainStrip profile{},fader{},value{},section{};
    int editor_y=0;
};
inline constexpr StudioGainLayout studio_gain_layout(int width,bool compact) noexcept {
    if(compact)return {{studio_header_inset,10,width-2*studio_header_inset-202,30},{width-studio_header_inset-196,10,92,30},{width-studio_header_inset-102,10,102,30},{0,0,0,0},0};
    const int x=width-studio_margin-270+14,y=studio_workspace_top;
    return {{},{x,y+83,136,30},{x+138,y+83,102,30},{x-4,y+61,248,59},y+132};
}
}
