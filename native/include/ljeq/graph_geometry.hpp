#pragma once
#include <algorithm>
#include <array>
#include <ljeq/api.h>
#include <cmath>
#include <span>
namespace ljeq {
// Shared drawing/hit-test coordinates. Gain nodes represent band gain, not
// the combined curve. Frequency is logarithmic; screen y increases downwards.
// Cut and notch filters have no band gain: their node sits on the 0 dB line.
template<class Band> constexpr bool gainless_band(const Band& b) noexcept {
    if constexpr(requires{b.kind;})return b.kind>=LJEQ_HPF&&b.kind<=LJEQ_LAST_FILTER;
    else return false;
}
template<class Band> constexpr double node_db(const Band& b) noexcept {return gainless_band(b)?0.:b.gain_db;}
struct GraphGeometry {
    double left,top,right,bottom;
    bool valid() const noexcept {return right>left&&bottom>top;}
    double x(double hz) const noexcept {return left+(right-left)*std::log10(std::clamp(hz,20.,20000.)/20.)/3.;}
    // Visible gain range. The editor narrows it to fit the response.
    double hi=36.,lo=-36.;
    double response_y(double db) const noexcept {return top+(bottom-top)*(hi-db)/(hi-lo);}
    double y(double db) const noexcept {return response_y(std::clamp(db,lo,hi));}
    // Keep handles inside the plot even when the gain is outside the view.
    double node_y(double db) const noexcept {
        return std::clamp(y(db),top+(bottom-top)*.024,top+(bottom-top)*.970);
    }
    // And whole at both ends of the frequency axis.
    double node_x(double hz) const noexcept {
        const double edge=std::min(12.,(right-left)*.011);
        return std::clamp(x(hz),left+edge,right-edge);
    }
    double hz(double px) const noexcept {
        return std::clamp(20.*std::pow(1000.,std::clamp((px-left)/(right-left),0.,1.)),20.,20000.);
    }
    double gain(double py) const noexcept {
        return std::clamp(hi-(hi-lo)*((py-top)/(bottom-top)),-LJEQ_MAX_BAND_GAIN_DB,LJEQ_MAX_BAND_GAIN_DB);
    }
};
struct BandPoint { double x,y; };
// Keep the preferred placement if it is clear. Otherwise use the closest
// free row above or below the handle. Only the readout moves, never the EQ.
inline double readout_top(const GraphGeometry& plot,std::span<const BandPoint> points,
        double y,double left,double width,double height,double radius,std::span<const double> curve={}) noexcept {
    const double low=plot.top+3,high=std::max(low,plot.bottom-height-3);
    const double gap=radius+3;
    const bool prefer_below=y-plot.top<(plot.bottom-plot.top)*.14;
    const auto find=[&](bool below){
        double pos=below?y+24:y-24-height;
        // Each shift clears at least one marker for the rest of this scan.
        for(std::size_t pass=0;pass<points.size()&&pos>=low&&pos<=high;++pass){
            const double previous=pos;
            for(const auto& p:points){
                if(p.x+gap<=left||p.x-gap>=left+width||p.y+gap<=pos||p.y-gap>=pos+height)continue;
                pos=below?p.y+gap:p.y-gap-height;
            }
            if(pos==previous)break;
        }
        return pos;
    };
    const double first=find(prefer_below),other=find(!prefer_below);
    const bool fits=first>=low&&first<=high;
    if(other>=low&&other<=high){
        if(!fits)return other;
        // Compare only the portion of the already computed response under
        // the label. Prefer a clear line, then the nearer of the two rows.
        if(curve.size()>1&&plot.valid()){
            const auto index=[&](double x){
                return std::clamp((x-plot.left)/(plot.right-plot.left),0.,1.)*(curve.size()-1);
            };
            const auto [lo,hi]=std::minmax_element(curve.begin()+std::size_t(index(left-4)),
                curve.begin()+std::size_t(std::ceil(index(left+width+4)))+1);
            const double top=plot.response_y(*hi)-4,bottom=plot.response_y(*lo)+4;
            const auto clear=[&](double pos){return pos+height<=top||pos>=bottom;};
            if(clear(first)!=clear(other))return clear(first)?first:other;
        }
        if(std::abs(other+height*.5-y)<std::abs(first+height*.5-y))return other;
    }
    if(fits)return first;
    return std::clamp(prefer_below?y+24:y-24-height,low,high);
}
// Horizontal graph edits are fine adjustments. Reserve the selected halo
// (13 DIPs), the next marker (5 DIPs) and room for both outlines. Derive
// neighbours from actual frequencies, including disabled and unsorted slots.
struct GraphFrequencyRange {
    double low=20,high=20000;
    double limit(double hz) const noexcept {return std::clamp(hz,low,high);}
};
inline GraphFrequencyRange graph_frequency_range(const GraphGeometry& g,
        const ljeq_settings_v1& settings,unsigned selected) noexcept {
    if(selected>=settings.count||settings.count>LJEQ_MAX_BANDS)return {20,20};
    const double centre=settings.bands[selected].hz;
    if(!g.valid())return {centre,centre};
    const double semitone=std::exp2(1./12.);
    const double gap=std::pow(1000.,std::min(1.,20./(g.right-g.left)));
    double low=std::max(20.,centre/semitone),high=std::min(20000.,centre*semitone);
    for(unsigned i=0;i<settings.count;++i){
        const double hz=settings.bands[i].hz;
        if(hz<centre)low=std::max(low,hz*gap);
        if(hz>centre)high=std::min(high,hz/gap);
    }
    // Existing close pairs may separate, but never snap or move closer.
    // Coincident centres in an imported profile can be pulled apart.
    return {std::min(low,centre),std::max(high,centre)};
}

// Latch one axis, the pointer offset and both limits on mouse-down.
// A stream of move events cannot walk the limits along with the node.
struct GraphDrag {
    bool frequency=false,moved=false;
    double start=0,origin=0;
    GraphFrequencyRange range{};
    static GraphDrag begin(const GraphGeometry& g,const ljeq_settings_v1& s,
                           unsigned selected,double x,double y,bool frequency) noexcept {
        const auto& b=s.bands[selected];
        // Without a gain axis, a drag moves the frequency over the full range.
        if(gainless_band(b))return {true,false,x,g.x(b.hz),GraphFrequencyRange{20,20000}};
        if(frequency)return {true,false,x,g.x(b.hz),graph_frequency_range(g,s,selected)};
        // Preserve the actual gain, including the part outside a zoomed view.
        return {false,false,y,g.response_y(b.gain_db),{}};
    }
    bool move(const GraphGeometry& g,double x,double y,ljeq_band_v1& b) noexcept {
        const double delta=(frequency?x:y)-start;
        if(!g.valid()||(!moved&&std::abs(delta)<2.))return false;
        moved=true;
        const double next=frequency?range.limit(g.hz(origin+delta)):g.gain(origin+delta);
        double& value=frequency?b.hz:b.gain_db;
        if(std::abs(value-next)<1.e-8)return false;
        value=next;
        b.enabled=1;
        return true;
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
    for(unsigned i=0;i<count;++i){const double dx=x-g.node_x(bands[i].hz),dy=y-g.node_y(node_db(bands[i])),distance=dx*dx+dy*dy;
        if(distance<nearest||(distance==nearest&&i==selected)){hit=i;nearest=distance;}}
    return hit;
}
}
