#pragma once
#include <cmath>
namespace ljeq {
// All studio layout coordinates are 96-DPI logical units (DIPs).
struct DpiGeometry {
    unsigned dpi=96;
    double factor() const noexcept {return (dpi?dpi:96)/96.;}
    int px(double dip) const noexcept {return static_cast<int>(std::lround(dip*factor()));}
    double dip(int pixel) const noexcept {return pixel/factor();}
    int extent(int pixels) const noexcept {return static_cast<int>(std::floor(dip(pixels)));}
};
}
