#pragma once
#include <cmath>
#include <numbers>
namespace ljeq {
// Stable evaluation of the existing normalized biquad, off the audio thread.
// Rotate both polynomials by exp(j*w); near DC/Nyquist avoid cos(w)-1
// cancellation by evaluating the endpoint correction with half-angle sine.
struct ResponsePoint {
    double sine=0, correction=0;
    bool upper=false;
    static ResponsePoint at(double w) noexcept {
        const bool upper=w>std::numbers::pi/2;
        const double x=upper?std::numbers::pi-w:w;
        const double h=std::sin(x*.5);
        return {std::sin(x),2*h*h,upper};
    }
};
struct ResponseValue {double db=0, phase=0;};
namespace response_detail {
inline double sum3(double a,double b,double c) noexcept {
    const double s=a+b,v=s-a;
    const double error=(a-(s-v))+(b-v);
    return (s+c)+error;
}
inline void polynomial(double c0,double c1,double c2,ResponsePoint p,double& re,double& im) noexcept {
    const double sign=p.upper?-1.:1.;
    re=std::fma(-sign*(c0+c2),p.correction,sum3(sign*c0,sign*c2,c1));
    im=(c0-c2)*p.sine;
}
}
template<class Coeff>
inline bool evaluate_biquad(const Coeff& c,ResponsePoint p,bool phase,ResponseValue& out) noexcept {
    double nr,ni,dr,di;
    response_detail::polynomial(c.b0,c.b1,c.b2,p,nr,ni);
    response_detail::polynomial(1.,c.a1,c.a2,p,dr,di);
    const double n=std::hypot(nr,ni),d=std::hypot(dr,di);
    if(!(d>0)||!std::isfinite(n)||!std::isfinite(d))return false;
    // A genuine notch can land exactly on a sample of the display grid.
    if(n==0){
        if(c.b0==0&&c.b1==0&&c.b2==0)return false;
        out={-300.,0.};return true;
    }
    const ResponseValue next{20*std::log10(n/d),phase?std::atan2(ni,nr)-std::atan2(di,dr):0.};
    if(!std::isfinite(next.db)||!std::isfinite(next.phase))return false;
    out=next;return true;
}
}
