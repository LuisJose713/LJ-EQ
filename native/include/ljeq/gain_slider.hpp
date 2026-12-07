#pragma once
#include <algorithm>
#include <cmath>
namespace ljeq {
// Presentation mapping only: 0..240 ticks represent -24..0 dB.
inline constexpr int gain_slider_max=240;
inline int gain_slider_position(double db) noexcept {
    if(!std::isfinite(db))return 0;
    return static_cast<int>(std::lround((std::clamp(db,-24.,0.)+24.)*10.));
}
inline constexpr double gain_slider_db(int position) noexcept {
    return (std::clamp(position,0,gain_slider_max)-gain_slider_max)/10.;
}
}
