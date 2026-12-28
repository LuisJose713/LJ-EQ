#pragma once
#include <ljeq/engine.hpp>
namespace ljeq {
// Temporary band audition; no profile mutation or gain boost. The bell
// uses a unity-peak bandpass, shelves use Butterworth low/high pass.
// Reserve 12 dB for transients and leave user playback volume unchanged.
inline bool prepare_audition(const ljeq_band_v1& band,double fs,Prepared& out) noexcept {
    if(!std::isfinite(fs)||fs<44100||fs>192000||
       !std::isfinite(band.hz)||band.hz<20||band.hz>20000||band.hz>=fs*.5||
       !std::isfinite(band.q)||band.q<.25||band.q>10||band.kind>LJEQ_LAST_FILTER)return false;
    const double w=2*std::numbers::pi*band.hz/fs,cs=std::cos(w),sn=std::sin(w);
    const double q=uses_q(band.kind)?band.q:std::numbers::sqrt2/2;
    const double a=sn/(2*q),d=1+a;
    double b0,b1,b2;
    if(uses_q(band.kind)){b0=a;b1=0;b2=-a;}
    else if(band.kind==LJEQ_LOW){b0=(1-cs)*.5;b1=1-cs;b2=b0;}
    else {b0=(1+cs)*.5;b1=-(1+cs);b2=b0;}
    Prepared p{};p.rate=fs;p.count=5;p.gain=std::pow(10.,-12./20.);
    p.stages[0]={b0/d,b1/d,b2/d,-2*cs/d,(1-a)/d};out=p;return true;
}
}
