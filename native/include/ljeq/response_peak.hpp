#pragma once
#include <algorithm>
#include <cmath>
#include <span>
namespace ljeq {
enum class PeakGrid { dense, interactive };
// Control-thread numerical search. Retains every baseline sample and refines
// sampled local maxima; it is an estimate, not a certified global bound.
template<class Evaluate>
bool refined_response_peak(double nyquist,Evaluate evaluate,double& out,
                           PeakGrid grid=PeakGrid::dense,std::span<const double> centres={},
                           double* peak_hz=nullptr) noexcept {
    if(!std::isfinite(nyquist)||nyquist<22050||nyquist>96000)return false;
    double peak=0,frequency=0;
    auto sample=[&](double hz,double& db){
        db=evaluate(hz);
        if(!std::isfinite(db))return false;
        if(db>peak){peak=db;frequency=hz;}
        return true;
    };
    auto refine=[&](double lo,double hi){
        constexpr double ratio=.6180339887498948482;
        double a=hi-ratio*(hi-lo),b=lo+ratio*(hi-lo),fa=0,fb=0;
        if(!sample(a,fa)||!sample(b,fb))return false;
        for(unsigned i=0;i<24;++i){
            if(fa<fb){lo=a;a=b;fa=fb;b=lo+ratio*(hi-lo);if(!sample(b,fb))return false;}
            else{hi=b;b=a;fb=fa;a=hi-ratio*(hi-lo);if(!sample(a,fa))return false;}
        }
        return true;
    };
    // Linear sub-bass grid joins the logarithmic sweep at 20 Hz.
    double x0=0,x1=20./64.,y0=0,y1=0;
    if(!sample(x0,y0)||!sample(x1,y1))return false;
    auto step=[&](double x2){
        double y2=0;if(!sample(x2,y2))return false;
        if(y1>=y0&&y1>=y2&&(y1-y0>1e-9||y1-y2>1e-9))
            if(!refine(x0,x2))return false;
        x0=x1;y0=y1;x1=x2;y1=y2;return true;
    };
    for(unsigned i=2;i<=64;++i)if(!step(20.*i/64.))return false;
    // Insert exact band centres into the sweep. A narrow maximum can lie
    // between two centres even when both fall inside one grid interval.
    auto advance=[&](double hz){
        while(!centres.empty()&&centres.front()<=hz){
            const double next=centres.front();
            centres=centres.subspan(1);
            if(next>x1&&!step(next))return false;
        }
        return hz<=x1||step(hz);
    };
    if(grid==PeakGrid::interactive){
        const double ratio=std::pow(1000.,1./320.);
        double hz=20;
        for(unsigned i=1;i<320;++i)if(!advance(hz*=ratio))return false;
        if(!advance(20000.))return false;
        for(unsigned i=1;i<=32;++i)if(!advance(20000.+(nyquist-20000.)*i/32))return false;
    }else{
        for(unsigned i=1;i<=4096;++i)
            if(!advance(20*std::pow(nyquist/20.,double(i)/4096)))return false;
    }
    double endpoint=0;if(!sample(nyquist,endpoint))return false;
    out=peak;
    if(peak_hz)*peak_hz=frequency;
    return true;
}
}
