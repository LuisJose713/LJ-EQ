#pragma once
#include <ljeq/response_precision.hpp>
namespace ljeq {
// Analytic derivative of the phase of a normalized biquad. The rotation
// cancels in the ratio, so no phase unwrapping or finite differences are needed.
// Returns samples, not device latency; negative local values are possible.
inline bool polynomial_phase_derivative(double c0,double c1,double c2,ResponsePoint p,double& out) noexcept {
    double re,im;
    response_detail::polynomial(c0,c1,c2,p,re,im);
    const double mag=std::hypot(re,im);
    if(!(mag>0)||!std::isfinite(mag))return false;
    const double cosine=(p.upper?-1.:1.)*(1-p.correction);
    const double dre=-(c0+c2)*p.sine,dim=(c0-c2)*cosine;
    const double next=(re/mag)*(dim/mag)-(im/mag)*(dre/mag);
    if(!std::isfinite(next))return false;
    out=next;return true;
}
template<class Coeff>
inline bool biquad_group_delay(const Coeff& c,double w,double& samples) noexcept {
    if(!std::isfinite(w)||w<0||w>std::numbers::pi)return false;
    const auto point=ResponsePoint::at(w);
    double num=0,den=0;
    if(!polynomial_phase_derivative(c.b0,c.b1,c.b2,point,num)||!polynomial_phase_derivative(1.,c.a1,c.a2,point,den))return false;
    const double next=den-num;
    if(!std::isfinite(next))return false;
    samples=next;return true;
}
}
