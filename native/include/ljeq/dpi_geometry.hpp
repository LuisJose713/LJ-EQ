#pragma once
#include <cmath>
#include <algorithm>
namespace ljeq {
// Quantize display sampling to 128 physical-pixel increments. Keep a
// minimum for narrow filters, bound work and cache reuse on small resizes.
inline unsigned response_samples(double pixels) noexcept {
    if(!std::isfinite(pixels)||pixels<=0)return 601;
    return static_cast<unsigned>(std::clamp(std::ceil(pixels/128.)*128.+1.,601.,4096.));
}
// While dragging the window, remap the existing log-frequency samples
// to the new rectangle. The final paint restores full physical resolution.
inline unsigned curve_samples_for_frame(double pixels,bool resizing,bool valid,unsigned cached) noexcept {
    if(resizing&&valid&&cached>=601&&cached<=4096)return cached;
    return response_samples(pixels);
}
// Display refresh is a presentation hint only. Do not derive DSP, audio
// analysis or timer periods from it. Bound interactive paint requests to 240
// per second; the compositor, workload and OS determine actual frame rate.
inline unsigned display_paint_hz(unsigned reported) noexcept {
    return reported>=24&&reported<=1000?std::min(reported,240u):60u;
}
inline double display_paint_interval_ms(unsigned reported) noexcept {
    return 1000./display_paint_hz(reported);
}
// All studio layout coordinates are 96-DPI logical units (DIPs).
struct DpiGeometry {
    unsigned dpi=96;
    double factor() const noexcept {return (dpi?dpi:96)/96.;}
    int px(double dip) const noexcept {return static_cast<int>(std::lround(dip*factor()));}
    double dip(int pixel) const noexcept {return pixel/factor();}
    int extent(int pixels) const noexcept {return static_cast<int>(std::floor(dip(pixels)));}
};
}
