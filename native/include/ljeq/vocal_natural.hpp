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
inline bool natural_vocal_preamp(double previous,double& result) noexcept {
    if(!std::isfinite(previous)||previous< -24||previous>0)return false;
    result=previous< -1?previous:-1.;return true;
}
}
