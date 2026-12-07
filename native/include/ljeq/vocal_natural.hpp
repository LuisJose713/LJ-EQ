#pragma once
#include <cmath>
namespace ljeq {
// Conservative, frequency-selective M/S presets, not source separation.
struct NaturalVocalShape {
    double hz=1600, gain_db=-6, q=.65;
};
inline constexpr NaturalVocalShape natural_vocal_shape(bool focus) noexcept {
    return {1600.,focus?-4.5:-6.,.65};
}
// Zero is deliberately rejected: selecting a preset would replace the EQ,
// not restore the original sound. Use Undo to restore the previous profile.
inline constexpr bool natural_vocal_shape_at(bool focus,unsigned percent,NaturalVocalShape& out) noexcept {
    if(percent==0||percent>100)return false;
    auto shape=natural_vocal_shape(focus);
    shape.gain_db*=percent/100.;out=shape;return true;
}
inline bool natural_vocal_preamp(double previous,double& result) noexcept {
    if(!std::isfinite(previous)||previous< -24||previous>0)return false;
    result=previous< -1?previous:-1.;return true;
}
}
