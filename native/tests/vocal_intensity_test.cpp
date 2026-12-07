#include <ljeq/vocal_natural.hpp>
#include <complex>
#include <numbers>
#include <iostream>
#include <stdexcept>
using namespace ljeq;
double response(NaturalVocalShape b,double fs,double hz){
    const double w=2*std::numbers::pi*b.hz/fs,c=std::cos(w),t=std::sin(w),a=std::pow(10.,b.gain_db/40.),alpha=t/(2*b.q);
    const auto z=std::polar(1.,-2*std::numbers::pi*hz/fs),z2=z*z;
    return 20*std::log10(std::abs((1+alpha*a-2*c*z+(1-alpha*a)*z2)/(1+alpha/a-2*c*z+(1-alpha/a)*z2)));
}
int main(){
    unsigned checks=0;
    auto check=[&](bool v){if(!v)throw std::runtime_error("vocal intensity");++checks;};
    for(bool focus:{false,true}){
        NaturalVocalShape invalid{123.,-2.,1.};
        for(unsigned p:{0u,101u,~0u}){check(!natural_vocal_shape_at(focus,p,invalid));check(invalid.hz==123&&invalid.gain_db==-2&&invalid.q==1);}
        double previous=0;
        for(unsigned p=1;p<=100;++p){
            NaturalVocalShape b{};check(natural_vocal_shape_at(focus,p,b));
            check(b.gain_db<previous&&b.hz==1600&&b.q==.65);previous=b.gain_db;
            check(std::abs(b.gain_db-natural_vocal_shape(focus).gain_db*p/100.)<1e-12);
            for(double fs:{44100.,48000.,96000.,192000.}){
                check(std::abs(response(b,fs,b.hz)-b.gain_db)<1e-8);
                for(double hz:{20.,80.,120.,12000.,20000.})check(std::abs(response(b,fs,hz))<.5);
            }
        }
        check(previous==natural_vocal_shape(focus).gain_db);
    }
    std::cout<<"PASS: "<<checks<<" intensity checks\n";
}
