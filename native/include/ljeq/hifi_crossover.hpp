#pragma once
#include <array>
#include <cmath>
#include <numbers>
namespace ljeq::hifi {
// LR4 = two identical second-order Butterworth sections; LR8 = two
// fourth-order Butterworth filters (four biquads). Both branches are
// phase matched at crossover, with -6.02 dB magnitude at the cutoff.
class HiFiCrossover {
    struct Coeff {double b0=1,b1=0,b2=0,a1=0,a2=0;};
    struct State {
        double z1=0,z2=0;
        double process(double x,const Coeff& c) noexcept {
            const double y=c.b0*x+z1;
            z1=c.b1*x-c.a1*y+z2;z2=c.b2*x-c.a2*y;
            if(std::abs(z1)<1e-30)z1=0;
            if(std::abs(z2)<1e-30)z2=0;
            return y;
        }
    };
    std::array<Coeff,4> lp{},hp{};
    std::array<std::array<State,4>,2> low{},high{};
    unsigned count=0;
public:
    struct Split{std::array<double,2> bass{},main{};};
    bool configure(unsigned rate,double hz,unsigned slope)noexcept{
        if(rate<44100||rate>192000||!std::isfinite(hz)||hz<40||hz>200||(slope!=24&&slope!=48))return false;
        const double k=std::tan(std::numbers::pi*hz/rate),k2=k*k;
        const unsigned n=slope==24?2:4;
        constexpr double q_low=.541196100146197,q_high=1.306562964876377;
        for(unsigned i=0;i<n;++i){
            const double q=slope==24?1./std::numbers::sqrt2:(i%2?q_high:q_low);
            const double a=1./(1.+k/q+k2),a1=2.*(k2-1.)*a,a2=(1.-k/q+k2)*a;
            lp[i]={k2*a,2*k2*a,k2*a,a1,a2};
            hp[i]={a,-2*a,a,a1,a2};
        }
        low={};high={};count=n;return true;
    }
    Split process(double l,double r)noexcept{
        Split out{};if(!count)return out;
        const double input[]={l,r};
        for(unsigned ch=0;ch<2;++ch){
            double a=std::isfinite(input[ch])?input[ch]:0.,b=a;
            for(unsigned i=0;i<count;++i){a=low[ch][i].process(a,lp[i]);b=high[ch][i].process(b,hp[i]);}
            out.bass[ch]=a;out.main[ch]=b;
        }
        return out;
    }
};
}
