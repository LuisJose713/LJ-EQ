#include <ljeq/group_delay.hpp>
#include <iostream>
#include <complex>
#include <limits>
#include <stdexcept>
#include <string>
using namespace ljeq;
struct Coeff {double b0,b1,b2,a1,a2;};
// Independent complex polynomial reference, shifted around z = +1 or -1.
// Apple arm64 long double is binary64: direct evaluation near DC loses
// meaningful digits. The shifted form avoids that cancellation without
// weakening the comparison tolerance or reusing the production derivative.
static long double reference_term(long double c0,long double c1,long double c2,double w){
    const bool upper=w>std::numbers::pi/2;
    const long double x=upper?static_cast<long double>(std::numbers::pi-w):static_cast<long double>(w);
    if(upper)c1=-c1;
    const auto h=std::sin(x/2);
    const std::complex<long double> q(-2*h*h,upper?std::sin(x):-std::sin(x));
    const auto u=1.L+q;
    long double sum=0,correction=0;
    for(auto c:{c0,c1,c2}){
        const auto next=sum+c;
        correction+=std::abs(sum)>=std::abs(c)?(sum-next)+c:(c-next)+sum;
        sum=next;
    }
    const auto p=(sum+correction)+(c1+2*c2)*q+c2*q*q;
    return std::real((c1*u+2*c2*u*u)/p);
}
int main(){
    unsigned checks=0;
    auto check_impl=[&](bool ok,int line){if(!ok)throw std::runtime_error("group delay at line "+std::to_string(line));++checks;};
#define check(...) check_impl((__VA_ARGS__),__LINE__)
    double result=0;
    for(unsigned i=0;i<=1000;++i){
        const double w=std::numbers::pi*i/1000.;
        check(biquad_group_delay(Coeff{1,0,0,0,0},w,result)&&result==0);
        check(biquad_group_delay(Coeff{0,1,0,0,0},w,result)&&std::abs(result-1)<1e-12);
        check(biquad_group_delay(Coeff{0,0,1,0,0},w,result)&&std::abs(result-2)<1e-12);
        for(double a:{-.95,-.5,.5,.95}){
            const double expected=(1-a*a)/(1+a*a+2*a*std::cos(w));
            check(biquad_group_delay(Coeff{a,1,0,a,0},w,result)&&std::abs(result-expected)<1e-9);
        }
    }
    // Compare against independent phase differences, away from endpoints.
    for(double fs:{44100.,48000.,96000.,192000.})for(double hz:{40.,1000.,16000.})for(double q:{.25,1.,10.})for(double gain:{-24.,-6.,6.,24.}){
        const double w0=2*std::numbers::pi*hz/fs,alpha=std::sin(w0)/(2*q),a=std::pow(10.,gain/40.),a0=1+alpha/a;
        const Coeff c{(1+alpha*a)/a0,-2*std::cos(w0)/a0,(1-alpha*a)/a0,-2*std::cos(w0)/a0,(1-alpha/a)/a0};
        for(double ratio:{.25,.5,1.,1.25}){
            const double w=w0*ratio,h=1e-8;
            if(w<=h||w>=std::numbers::pi-h)continue;
            ResponseValue l{},r{};
            check(evaluate_biquad(c,ResponsePoint::at(w-h),true,l)&&evaluate_biquad(c,ResponsePoint::at(w+h),true,r));
            const double estimate=-std::remainder(r.phase-l.phase,2*std::numbers::pi)/(2*h);
            check(biquad_group_delay(c,w,result)&&std::abs(result-estimate)<.005+std::abs(result)*1e-5);
            const double reference=double(reference_term(c.b0,c.b1,c.b2,w)-reference_term(1.L,c.a1,c.a2,w));
            check(std::abs(result-reference)<1e-7+std::abs(reference)*1e-10);
        }
    }
    result=123;
    check(!biquad_group_delay(Coeff{0,0,0,0,0},1,result)&&result==123);
    for(double bad:{-1.,4.,std::numeric_limits<double>::quiet_NaN()})check(!biquad_group_delay(Coeff{1,0,0,0,0},bad,result)&&result==123);
    std::cout<<"PASS: "<<checks<<" group delay checks\n";
}
