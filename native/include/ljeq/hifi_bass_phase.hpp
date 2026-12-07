#pragma once
#include <cmath>
#include <numbers>
namespace ljeq::hifi {
// First-order all-pass phase lag referenced to the crossover frequency.
// 0 is a bypass; 180 is polarity inversion. Intermediate angles describe
// phase only at the specified reference frequency, not broadband delay.
class BassPhase {
    double a=0,x1=0,y1=0;
    unsigned mode=0;
public:
    bool configure(unsigned rate,double hz,double degrees)noexcept{
        if(rate<44100||rate>192000||!std::isfinite(hz)||hz<40||hz>200||
           !std::isfinite(degrees)||degrees<0||degrees>180)return false;
        double next=0;unsigned m=degrees==0?0:degrees==180?1:2;
        if(m==2){
            const double ratio=std::tan(degrees*std::numbers::pi/360.)/std::tan(std::numbers::pi*hz/rate);
            next=(1.-ratio)/(1.+ratio);
            if(!std::isfinite(next)||std::abs(next)>=1.)return false;
        }
        a=next;mode=m;x1=y1=0;return true;
    }
    double process(double x)noexcept{
        if(!mode)return x;if(mode==1)return -x;
        const double y=a*x+x1-a*y1;x1=x;y1=std::abs(y)<1e-30?0.:y;return y;
    }
};
// Optional second-order high-pass for subsonic content. Not speaker
// excursion protection; actual enclosure limits remain hardware-specific.
class Subsonic {
    double b0=1,b1=0,b2=0,a1=0,a2=0,z1=0,z2=0;
    bool enabled=false;
public:
    bool configure(unsigned rate,double hz)noexcept{
        if(rate<44100||rate>192000||!std::isfinite(hz)||(hz!=0&&(hz<10||hz>35)))return false;
        enabled=hz!=0;z1=z2=0;
        if(enabled){
            const double k=std::tan(std::numbers::pi*hz/rate),k2=k*k;
            const double n=1./(1.+std::numbers::sqrt2*k+k2);
            b0=n;b1=-2*n;b2=n;a1=2*(k2-1)*n;a2=(1-std::numbers::sqrt2*k+k2)*n;
        }
        return true;
    }
    double process(double x)noexcept{
        if(!enabled)return x;
        const double y=b0*x+z1;z1=b1*x-a1*y+z2;z2=b2*x-a2*y;
        if(std::abs(z1)<1e-30)z1=0;if(std::abs(z2)<1e-30)z2=0;return y;
    }
};
}
