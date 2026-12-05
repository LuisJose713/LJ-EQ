#pragma once
#include <array>
#include <cmath>
#include <cstddef>
#include <numbers>
#include <algorithm>

namespace ljeq {
constexpr std::size_t max_bands=12, max_channels=2;
enum class Kind { low, bell, high };
struct Band { Kind kind=Kind::bell; double hz=1000, gain=0, q=1, slope=.85; bool enabled=true; };
struct Settings { std::array<Band,max_bands> bands{}; std::size_t count=8; double preamp=0; bool bypass=false; };
struct Coeff { double b0=1,b1=0,b2=0,a1=0,a2=0; };
struct Prepared { std::array<Coeff,max_bands> stages{}; std::size_t count=0; double gain=1; double rate=0; };
inline bool prepare(const Settings& s,double rate,Prepared& out) noexcept {
    if(!std::isfinite(rate)||rate<44100||rate>192000||s.count<5||s.count>max_bands||!std::isfinite(s.preamp)||s.preamp < -24||s.preamp>0)return false;
    Prepared p{}; p.rate=rate;p.count=s.count;p.gain=s.bypass?1:std::pow(10.,s.preamp/20.);
    for(std::size_t i=0;i<s.count;++i){
        const auto& b=s.bands[i];
        if((b.kind!=Kind::low&&b.kind!=Kind::bell&&b.kind!=Kind::high)||!std::isfinite(b.hz)||b.hz<20||b.hz>20000||b.hz>=rate/2||!std::isfinite(b.gain)||std::abs(b.gain)>12||!std::isfinite(b.q)||b.q<.25||b.q>10||!std::isfinite(b.slope)||b.slope<.1||b.slope>1)return false;
        if(s.bypass||!b.enabled||b.gain==0)continue;
        double w=2*std::numbers::pi*b.hz/rate,c=std::cos(w),t=std::sin(w),a=std::pow(10.,b.gain/40.),b0,b1,b2,a0,a1,a2;
        if(b.kind==Kind::bell){double alpha=t/(2*b.q);b0=1+alpha*a;b1=-2*c;b2=1-alpha*a;a0=1+alpha/a;a1=-2*c;a2=1-alpha/a;}
        else {double beta=std::sqrt(a)*t*std::sqrt((a+1/a)*(1/b.slope-1)+2),plus=a+1,minus=a-1;
            if(b.kind==Kind::low){b0=a*(plus-minus*c+beta);b1=2*a*(minus-plus*c);b2=a*(plus-minus*c-beta);a0=plus+minus*c+beta;a1=-2*(minus+plus*c);a2=plus+minus*c-beta;}
            else{b0=a*(plus+minus*c+beta);b1=-2*a*(minus+plus*c);b2=a*(plus+minus*c-beta);a0=plus-minus*c+beta;a1=2*(minus-plus*c);a2=plus-minus*c-beta;}}
        p.stages[i]={b0/a0,b1/a0,b2/a0,a1/a0,a2/a0};
    }
    out=p;return true;
}
// One audio-thread owner. Prepare on control thread; deliver validated snapshots at block boundaries.
// No allocation, locks, I/O, or coefficient calculation in process(). Float PCM in/out, double DSP.
class Engine {
    struct Bank {
        Prepared p{}; std::array<std::array<double,max_bands>,max_channels> z1{},z2{};
        double sample(double x,std::size_t ch) noexcept {
            for(std::size_t i=0;i<p.count;++i){const auto& c=p.stages[i];double y=c.b0*x+z1[ch][i];z1[ch][i]=c.b1*x-c.a1*y+z2[ch][i];z2[ch][i]=c.b2*x-c.a2*y;x=y;}
            return x*p.gain;
        }
    };
    Bank current{},next{};std::size_t channels=0,fade=0,fade_total=0;bool changing=false;
public:
    bool reset(const Prepared& p,std::size_t ch) noexcept {
        if(ch<1||ch>max_channels||p.count<5||p.count>max_bands||!std::isfinite(p.rate)||p.rate<44100||p.rate>192000)return false;
        current={};current.p=p;next={};channels=ch;fade=0;fade_total=static_cast<std::size_t>(p.rate/50);changing=false;return true;
    }
    // Returns false while fading; caller coalesces pending changes and retries on next block.
    bool transition(const Prepared& p) noexcept {
        if(!channels||changing||p.rate!=current.p.rate||p.count<5||p.count>max_bands)return false;
        next={};next.p=p;fade=0;changing=true;return true;
    }
    bool process(float* samples,std::size_t frames) noexcept {
        if(!channels||!samples)return false;
        bool over=false;
        for(std::size_t f=0;f<frames;++f){
            const double mix=changing?double(fade+1)/fade_total:0;
            for(std::size_t ch=0;ch<channels;++ch){auto& slot=samples[f*channels+ch];double x=std::isfinite(slot)?slot:0.;double y=current.sample(x,ch);if(changing)y+=mix*(next.sample(x,ch)-y);if(!std::isfinite(y)){y=0;over=true;}over|=std::abs(y)>1.;slot=static_cast<float>(std::clamp(y,-1.,1.));}
            if(changing&&++fade==fade_total){current=next;changing=false;}
        }
        return over;
    }
};
}
