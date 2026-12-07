#include <ljeq/response_precision.hpp>
#include <array>
#include <complex>
#include <iostream>
#include <stdexcept>
#include <limits>
using namespace ljeq;
struct Coeff {double b0,b1,b2,a1,a2;};
// Independent extended precision evaluation of the same stored coefficients.
int main(){
    unsigned checks=0;double old_max=0,new_max=0;
    auto check=[&](bool ok){if(!ok)throw std::runtime_error("response precision");++checks;};
    for(double fs:{44100.,48000.,96000.,192000.})for(double center:{20.,40.,1000.,18000.})for(double q:{.25,1.,10.})for(double gain:{-24.,-6.,6.,24.}){
        const double w=2*std::numbers::pi*center/fs,alpha=std::sin(w)/(2*q),a=std::pow(10.,gain/40.),a0=1+alpha/a;
        const Coeff c{(1+alpha*a)/a0,-2*std::cos(w)/a0,(1-alpha*a)/a0,-2*std::cos(w)/a0,(1-alpha/a)/a0};
        for(double f:{0.,.01,1.,20.,40.,1000.,18000.,fs*.5-1.,fs*.5}){
            const double x=2*std::numbers::pi*f/fs;
            const auto z=std::polar(1.,-x),z2=z*z;
            const auto old=(c.b0+c.b1*z+c.b2*z2)/(1.+c.a1*z+c.a2*z2);
            const auto zl=std::polar(1.L,-static_cast<long double>(x)),zl2=zl*zl;
            const auto r=(static_cast<long double>(c.b0)+static_cast<long double>(c.b1)*zl+static_cast<long double>(c.b2)*zl2)/(1.L+static_cast<long double>(c.a1)*zl+static_cast<long double>(c.a2)*zl2);
            const double ref=double(20*std::log10(std::abs(r)));
            ResponseValue result{};check(evaluate_biquad(c,ResponsePoint::at(x),true,result));
            const double err=std::abs(result.db-ref),prev=std::abs(20*std::log10(std::abs(old))-ref);
            old_max=std::max(old_max,prev);new_max=std::max(new_max,err);
            check(err<1e-7);check(std::abs(std::remainder(result.phase-double(std::arg(r)),2*std::numbers::pi))<1e-7);
        }
    }
    for(double w:{0.,.001,1.,std::numbers::pi}){
        ResponseValue r{};check(evaluate_biquad(Coeff{1,0,0,0,0},ResponsePoint::at(w),true,r)&&r.db==0&&r.phase==0);
    }
    ResponseValue r{123,456};check(!evaluate_biquad(Coeff{0,0,0,0,0},ResponsePoint::at(1),true,r)&&r.db==123&&r.phase==456);
    std::cout<<"PASS: "<<checks<<" checks; old max "<<old_max<<" dB; new max "<<new_max<<" dB\n";
}
