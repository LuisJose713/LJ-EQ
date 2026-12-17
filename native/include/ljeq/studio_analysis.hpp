#pragma once
#include <ljeq/api.h>
#include <ljeq/console_meter.hpp>

namespace ljeq::analysis {
// Throttle only idle full-window paints, not endpoint monitoring, profile
// publication or live analysis. Changes and the first idle tick are immediate.
inline bool monitor_repaint_due(uint64_t now,uint64_t& next_idle,bool active,bool changed) noexcept {
    if(!active&&!changed&&now<next_idle)return false;
    next_idle=now+500;
    return true;
}
// Invalid channels must not turn into silence or a plausible stereo maximum.
inline ConsoleMeter channel_maximum(double left,double right,bool available) noexcept {
    if(!available||!std::isfinite(left)||!std::isfinite(right)||left<0||right<0)return {};
    return console_meter_linear(std::max(left,right),true);
}
inline bool incomplete(const ljeq_loudness_v1& v) noexcept {
    return (v.flags&(LJEQ_LOUD_OVERFLOW|LJEQ_LOUD_LOSS))||v.gaps||v.dropped_frames;
}
inline unsigned usable_loudness(const ljeq_loudness_v1& v) noexcept {
    constexpr unsigned history=LJEQ_LOUD_I_READY|LJEQ_LOUD_R_READY|LJEQ_LOUD_R_60S;
    return incomplete(v)?v.flags&~history:v.flags;
}

inline bool valid(const ljeq_spectrum_v1& f) noexcept {
    return f.fft_size>=1024&&f.fft_size<=2*(LJEQ_SPECTRUM_MAX_BINS-1)&&
        !(f.fft_size&(f.fft_size-1))&&f.rate>=44100&&f.rate<=192000&&
        f.bins==f.fft_size/2+1&&f.end_frame>=f.fft_size;
}
inline double magnitude(float x) noexcept {return std::isfinite(x)&&x>0?x:0.;}

// Preserve narrow treble peaks between the main EQ graph's logarithmic
// samples. Use interpolation only where multiple points share one FFT bin.
template<class Point>
void project(const ljeq_spectrum_v1& f,unsigned points,Point emit){
    if(!valid(f)||points<2)return;
    const double step=double(f.rate)/f.fft_size;
    const auto frequency=[](double pos){return 20.*std::exp(std::log(1000.)*std::clamp(pos,0.,1.));};
    const auto last=unsigned(std::floor(20000./step));
    const auto amplitude=[&](unsigned i){return std::max(magnitude(f.left[i]),magnitude(f.right[i]));};
    unsigned bin=unsigned(std::ceil(20./step));
    for(unsigned k=0;k<points;++k){
        const double hz=frequency(double(k)/(points-1));
        const double edge=frequency((k+.5)/(points-1));
        const double index=hz/step;
        const unsigned j=unsigned(index);
        double value=std::lerp(amplitude(j),amplitude(j+1),index-j);
        while(bin<=last&&bin*step<=edge)value=std::max(value,amplitude(bin++));
        emit(k,hz,value);
    }
}
}
