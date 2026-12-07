#include <ljeq/vocal_natural.hpp>
#include <complex>
#include <numbers>
#include <iostream>
#include <limits>
#include <stdexcept>
// Same normalized RBJ peaking response equation used in engine.hpp::prepare.
// This checks the shape mathematically, not the installed host or playback.
double response(ljeq::NaturalVocalShape b,double fs,double hz){
    const double w=2*std::numbers::pi*b.hz/fs,c=std::cos(w),t=std::sin(w),a=std::pow(10.,b.gain_db/40.),alpha=t/(2*b.q);
    const auto z=std::polar(1.,-2*std::numbers::pi*hz/fs),z2=z*z;
    return 20*std::log10(std::abs((1+alpha*a-2*c*z+(1-alpha*a)*z2)/(1+alpha/a-2*c*z+(1-alpha/a)*z2)));
}
int main(){
    unsigned checks=0;
    auto check=[&](bool ok){if(!ok)throw std::runtime_error("natural vocal regression");++checks;};
    for(bool focus:{false,true})for(double fs:{44100.,48000.,96000.,192000.}){
        const auto b=ljeq::natural_vocal_shape(focus);
        check(std::abs(response(b,fs,b.hz)-b.gain_db)<1e-8);
        for(double hz:{20.,40.,80.,120.,12000.,16000.,20000.})check(std::abs(response(b,fs,hz))<.5);
        for(unsigned i=0;i<=1000;++i){
            const double hz=20*std::pow(1000.,i/1000.);
            const double db=response(b,fs,hz);check(std::isfinite(db)&&db<=1e-8&&db>=b.gain_db-1e-8);
        }
    }
    for(int i=-240;i<=0;++i){double p=99,previous=i/10.;check(ljeq::natural_vocal_preamp(previous,p));check(p<=previous&&p>=-24&&p<=-1);}
    for(double invalid:{-25.,1.,std::numeric_limits<double>::quiet_NaN()}){double p=99;check(!ljeq::natural_vocal_preamp(invalid,p)&&p==99);}
    std::cout<<"PASS: "<<checks<<" natural vocal shape checks\n";
}
