#include <ljeq/group_delay.hpp>
#include <iostream>
#include <complex>
#include <limits>
#include <stdexcept>
using namespace ljeq;
struct Coeff {double b0,b1,b2,a1,a2;};
int main(){
  try {
    unsigned checks=0;
    auto check=[&](bool ok){if(!ok)throw std::runtime_error("group delay");++checks;};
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
            // Independent complex logarithmic derivative, evaluated around z=1.
            // MSVC long double has only double precision. Avoid subtracting nearly
            // equal O(1) complex terms for low-frequency, high-Q filters.
            const long double angle=w,half=std::sin(angle/2);
            const std::complex<long double> u(-2*half*half,-std::sin(angle));
            const auto z=1.L+u;
            const auto derivative=[&](long double c0,long double c1,long double c2){
                const long double sum=(c0+c1)+c2;
                const long double slope=c1+2*c2;
                const auto polynomial=sum+u*(slope+c2*u);
                return std::real(z*(slope+2*c2*u)/polynomial);
            };
            const double reference=double(derivative(c.b0,c.b1,c.b2)-derivative(1.L,c.a1,c.a2));
            if(!(std::abs(result-reference)<1e-7+std::abs(reference)*1e-10)){
                std::cerr<<"group delay analytic reference: fs="<<fs<<" hz="<<hz<<" q="<<q<<" gain="<<gain<<" ratio="<<ratio<<" actual="<<result<<" reference="<<reference<<'\n';
                check(false);
            }
            ++checks;
        }
    }
    result=123;
    check(!biquad_group_delay(Coeff{0,0,0,0,0},1,result)&&result==123);
    for(double bad:{-1.,4.,std::numeric_limits<double>::quiet_NaN()})check(!biquad_group_delay(Coeff{1,0,0,0,0},bad,result)&&result==123);
    std::cout<<"PASS: "<<checks<<" group delay checks\n";
  } catch(const std::exception& error){std::cerr<<error.what()<<'\n';return 1;}
}
