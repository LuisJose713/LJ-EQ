#pragma once
#include <algorithm>
#include <array>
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
// Each distinct centre owns one contiguous region on the log axis. Search
// for its last segment instead of testing every filter at every pixel. Lower
// original indices still win exact ties, including superimposed filters.
template<class Draw>
void response_band_runs(const GraphGeometry& g,const ljeq_settings_v1& settings,unsigned samples,Draw draw){
    if(!g.valid()||!settings.count||settings.count>LJEQ_MAX_BANDS||samples<2)return;
    struct Centre { double x;unsigned band; };
    std::array<Centre,LJEQ_MAX_BANDS> centres{};
    for(unsigned i=0;i<settings.count;++i)centres[i]={g.x(settings.bands[i].hz),i};
    const auto end=centres.begin()+settings.count;
    std::sort(centres.begin(),end,[](Centre a,Centre b){
        return a.x==b.x?a.band<b.band:a.x<b.x;
    });
    const auto last=std::unique(centres.begin(),end,[](Centre a,Centre b){return a.x==b.x;});
    unsigned first=0;
    for(auto it=centres.begin();it!=last&&first<samples-1;++it){
        unsigned lo=first,hi=samples-1;
        if(it+1==last){draw(first,hi,it->band);break;}
        const auto next=*(it+1);
        while(lo<hi){
            const unsigned mid=lo+(hi-lo)/2;
            const double x=g.left+(g.right-g.left)*(mid+.5)/(samples-1);
            const auto d=std::abs(x-it->x),other=std::abs(x-next.x);
            if(other<d||(other==d&&next.band<it->band))hi=mid;
            else lo=mid+1;
        }
        if(lo!=first)draw(first,lo,it->band);
        first=lo;
    }
}
// Nearest node in logical pixels; prefer the active band for overlapping nodes.
template<class Band> unsigned nearest_band(const GraphGeometry& g,const Band* bands,unsigned count,unsigned selected,double x,double y,double radius) noexcept {
    if(!g.valid()||!bands||radius<=0)return count;
    unsigned hit=count;double nearest=radius*radius;
    for(unsigned i=0;i<count;++i){const double dx=x-g.x(bands[i].hz),dy=y-g.y(bands[i].gain_db),distance=dx*dx+dy*dy;
        if(distance<nearest||(distance==nearest&&i==selected)){hit=i;nearest=distance;}}
    return hit;
}
}
