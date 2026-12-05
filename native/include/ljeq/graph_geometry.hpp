#pragma once
#include <algorithm>
#include <ljeq/api.h>
#include <cmath>
namespace ljeq {
// Shared drawing/hit-test coordinates. Gain nodes represent band gain, not
// the combined curve. Frequency is logarithmic; screen y increases downwards.
struct GraphGeometry {
    double left,top,right,bottom;
    bool valid() const noexcept {return right>left&&bottom>top;}
    double x(double hz) const noexcept {return left+(right-left)*std::log10(std::clamp(hz,20.,20000.)/20.)/3.;}
    static constexpr double range=36.;
    double y(double db) const noexcept {return top+(bottom-top)*(range-std::clamp(db,-range,range))/(2*range);}
    double hz(double px) const noexcept {
        return std::clamp(20.*std::pow(1000.,std::clamp((px-left)/(right-left),0.,1.)),20.,20000.);
    }
    double gain(double py) const noexcept {
        return std::clamp(range-2*range*((py-top)/(bottom-top)),-LJEQ_MAX_BAND_GAIN_DB,LJEQ_MAX_BAND_GAIN_DB);
    }
};
// Nearest node in logical pixels; prefer the active band for overlapping nodes.
template<class Band> unsigned nearest_band(const GraphGeometry& g,const Band* bands,unsigned count,unsigned selected,double x,double y,double radius) noexcept {
    if(!g.valid()||!bands||radius<=0)return count;
    unsigned hit=count;double nearest=radius*radius;
    for(unsigned i=0;i<count;++i){const double dx=x-g.x(bands[i].hz),dy=y-g.y(bands[i].gain_db),distance=dx*dx+dy*dy;
        if(distance<nearest||(distance==nearest&&i==selected)){hit=i;nearest=distance;}}
    return hit;
}
}
