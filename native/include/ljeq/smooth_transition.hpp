#pragma once
#include <cstddef>
namespace ljeq {
// C1-continuous interpolation, zero slope at both endpoints. One
// scalar shared by all channels; no trigonometry or allocation per frame.
// Does not change transition length or add buffering.
inline constexpr double smooth_transition(std::size_t step,std::size_t total) noexcept {
    if(!total||step>=total)return 1.;
    if(!step)return 0.;
    const double t=static_cast<double>(step)/static_cast<double>(total);
    return t*t*(3.-2.*t);
}
}
