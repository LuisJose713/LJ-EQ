#include <ljeq/response_peak.hpp>
#include <complex>
#include <numbers>
#include <limits>
#include <iostream>
#include <stdexcept>
using namespace ljeq;
struct Bell {double hz,db,q;};
// RBJ peaking response, independently evaluated on the unit circle.
double response(Bell b,double fs,double hz){
    const double w=2*std::numbers::pi*b.hz/fs,c=std::cos(w),alpha=std::sin(w)/(2*b.q),a=std::pow(10.,b.db/40.);
    const auto z=std::polar(1.,-2*std::numbers::pi*hz/fs),z2=z*z;
    return 20*std::log10(std::abs((1+alpha*a-2*c*z+(1-alpha*a)*z2)/(1+alpha/a-2*c*z+(1-alpha/a)*z2)));
}
int main(){
    unsigned checks=0;double biggest_old_error=0,biggest_new_error=0;
    auto check=[&](bool v){if(!v)throw std::runtime_error("response peak");++checks;};
    double peak=99;
    check(refined_response_peak(24000.,[](double){return 0.;},peak)&&peak==0);
    check(refined_response_peak(24000.,[](double f){return 3.-(f-9.23)*(f-9.23);},peak)&&std::abs(peak-3)<1e-9);
    peak=99;check(!refined_response_peak(24000.,[](double f){return f==0?std::numeric_limits<double>::quiet_NaN():0.;},peak)&&peak==99);
    check(!refined_response_peak(0.,[](double){return 0.;},peak)&&peak==99);
    for(double fs:{44100.,48000.,96000.,192000.})for(double base:{21.,90.,1000.,8000.,18000.})for(double q:{2.,5.,10.}){
        const Bell a{base,24,q},b{base*1.06,18,q};
        auto eval=[&](double f){return response(a,fs,f)+response(b,fs,f);};
        double old=std::max({0.,eval(0),eval(fs/2),eval(a.hz),eval(b.hz)});
        for(unsigned i=0;i<=4096;++i)old=std::max(old,eval(20*std::pow((fs/2)/20.,double(i)/4096)));
        check(refined_response_peak(fs/2,eval,peak));
        peak=std::max({peak,eval(a.hz),eval(b.hz)});
        check(peak>=old-1e-10);
        double dense=0;
        for(unsigned i=0;i<=200000;++i)dense=std::max(dense,eval(20*std::pow((fs/2)/20.,double(i)/200000)));
        check(peak>=dense-1e-5);check(std::abs(peak-dense)<.001);
        biggest_old_error=std::max(biggest_old_error,dense-old);
        biggest_new_error=std::max(biggest_new_error,dense-peak);
    }
    check(biggest_old_error>1e-4);check(biggest_new_error<1e-5);
    std::cout<<"PASS: "<<checks<<" checks; maximum baseline underestimate "<<biggest_old_error<<" dB; refined "<<biggest_new_error<<" dB\n";
}
