#pragma once
namespace ljeq {
// Coordinates in logical DIPs. The first row is the persistent gain strip.
struct GainStrip {int x,y,w,h;};
struct StudioGainLayout {
    GainStrip profile{},fader{},value{},section{};
    int editor_y=0;
};
inline constexpr StudioGainLayout studio_gain_layout(int width,bool compact) noexcept {
    if(compact)return {{12,10,width-226,30},{width-208,10,92,30},{width-114,10,102,30},{0,0,0,0},0};
    const int x=width-276;
    return {{},{x,165,136,30},{x+138,165,102,30},{x-4,143,248,59},214};
}
}
