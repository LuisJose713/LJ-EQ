#pragma once
#include <algorithm>
#include <cmath>
namespace ljeq {
// Shared drawing/hit-test coordinates. Gain nodes represent band gain, not
// the combined curve. Frequency is logarithmic; screen y increases downwards.
struct GraphGeometry {
    double left,top,right,bottom;
    bool valid() const noexcept {return right>left&&bottom>top;}
    double x(double hz) const noexcept {return left+(right-left)*std::log10(std::clamp(hz,20.,20000.)/20.)/3.;}
    double y(double db) const noexcept {return top+(bottom-top)*(24.-std::clamp(db,-24.,24.))/48.;}
    double hz(double px) const noexcept {
        return std::clamp(20.*std::pow(1000.,std::clamp((px-left)/(right-left),0.,1.)),20.,20000.);
    }
    double gain(double py) const noexcept {
        return std::clamp(24.-48.*((py-top)/(bottom-top)),-12.,12.);
    }
};
}
