#pragma once
#include <array>
#include <cmath>
#include <numbers>
namespace ljeq {
// Independent stereo LR4 low/high branches. No clipping, summing to mono,
// routing or loudspeaker correction. Configure/reset only while quiescent.
class Crossover {
    struct Coeff {double b0,b1,b2,a1,a2;};
    struct Section {
        double z1=0,z2=0;
        double process(double x,const Coeff& c) noexcept {
            const double y=c.b0*x+z1;
            z1=c.b1*x-c.a1*y+z2;z2=c.b2*x-c.a2*y;
            return y;
        }
    };
    Coeff lp{1,0,0,0,0},hp{0,0,0,0,0};
    std::array<std::array<Section,2>,2> low{},high{};
    bool ready=false;
public:
    struct Split {std::array<double,2> bass{},main{};};
    bool configure(double rate,double hz) noexcept {
        if(!std::isfinite(rate)||rate<44100||rate>192000||!std::isfinite(hz)||hz<40||hz>250)return false;
        const double k=std::tan(std::numbers::pi*hz/rate),k2=k*k;
        const double n=1./(1.+std::numbers::sqrt2*k+k2);
        const double a1=2.*(k2-1.)*n,a2=(1.-std::numbers::sqrt2*k+k2)*n;
        lp={k2*n,2*k2*n,k2*n,a1,a2};hp={n,-2*n,n,a1,a2};
        reset();ready=true;return true;
    }
    void reset() noexcept {low={};high={};}
    Split process(double l,double r) noexcept {
        Split out{};if(!ready)return out;
        const double in[]={std::isfinite(l)?l:0.,std::isfinite(r)?r:0.};
        for(unsigned c=0;c<2;++c){
            double a=in[c],b=a;
            for(unsigned i=0;i<2;++i){a=low[c][i].process(a,lp);b=high[c][i].process(b,hp);}
            out.bass[c]=a;out.main[c]=b;
        }
        return out;
    }
};
}
