#pragma once
#include <algorithm>
#include <array>
#include <cmath>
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

// Analyze once when the user freezes the graph. The centre of an FFT bin
// is a measurement at this resolution, not an estimate of a song's pitch.
struct FrozenPeak {
    double hz=0,db=0;
    unsigned nearest(const ljeq_settings_v1& s)const noexcept{
        if(!(hz>=20&&hz<=20000)||s.count>LJEQ_MAX_BANDS)return LJEQ_MAX_BANDS;
        unsigned best=LJEQ_MAX_BANDS;
        double ratio=INFINITY;
        for(unsigned i=0;i<s.count;++i){
            const auto f=s.bands[i].hz;
            if(!s.bands[i].enabled||!(f>=20&&f<=20000))continue;
            const auto distance=f>hz?f/hz:hz/f;
            if(distance<ratio){best=i;ratio=distance;}
        }
        return best;
    }
};
inline FrozenPeak frozen_peak(const ljeq_spectrum_v1& f)noexcept{
    if(!valid(f)||f.gaps||f.dropped_frames)return {};
    const double step=double(f.rate)/f.fft_size;
    double maximum=0;
    unsigned bin=0;
    for(unsigned i=unsigned(std::ceil(20./step));i<f.bins&&i*step<=20000.;++i){
        const double l=f.left[i],r=f.right[i];
        if(!std::isfinite(l)||!std::isfinite(r)||l<0||r<0)return {};
        const auto value=std::max(l,r);
        if(value>maximum){maximum=value;bin=i;}
    }
    if(maximum<=.0001)return {};
    return {bin*step,20.*std::log10(maximum)};
}

inline double plot_frequency(double pos) noexcept {
    return 20.*std::exp(std::log(1000.)*std::clamp(pos,0.,1.));
}
// Preserve narrow treble peaks between the main EQ graph's logarithmic
// samples. Use interpolation only where multiple points share one FFT bin.
template<class Point>
void project(const ljeq_spectrum_v1& f,unsigned points,Point emit){
    if(!valid(f)||points<2)return;
    const double step=double(f.rate)/f.fft_size;
    const auto last=unsigned(std::floor(20000./step));
    const auto amplitude=[&](unsigned i){return std::max(magnitude(f.left[i]),magnitude(f.right[i]));};
    unsigned bin=unsigned(std::ceil(20./step));
    for(unsigned k=0;k<points;++k){
        const double hz=plot_frequency(double(k)/(points-1));
        const double edge=plot_frequency((k+.5)/(points-1));
        const double index=hz/step;
        const unsigned j=unsigned(index);
        double value=std::lerp(amplitude(j),amplitude(j+1),index-j);
        while(bin<=last&&bin*step<=edge)value=std::max(value,amplitude(bin++));
        emit(k,hz,value);
    }
}

inline constexpr unsigned plot_points=301;
inline double plot_level(double magnitude) noexcept {
    const double db=magnitude>0?20*std::log10(magnitude):-100.;
    return (std::clamp(db,-100.,0.)+100.)/100.;
}

// Display only. Use the end of each published FFT as the clock so repaints
// and UI refresh speeds cannot extend a peak's lifetime.
class SpectrumPeaks {
    struct Point { double live=0,peak=0; uint64_t age=0; };
    std::array<Point,plot_points> points{};
    uint64_t last=0,gaps=0,dropped=0;
    unsigned rate=0,size=0;
public:
    void clear() noexcept {last=0;}
    bool ready() const noexcept {return last!=0;}
    double level(unsigned i) const noexcept {return ready()&&i<points.size()?points[i].peak:0.;}
    double live(unsigned i) const noexcept {return ready()&&i<points.size()?points[i].live:0.;}
    void observe(const ljeq_spectrum_v1& f) noexcept {
        if(!valid(f)){clear();return;}
        const bool restart=!last||f.rate!=rate||f.fft_size!=size||f.end_frame<last||
                           f.gaps!=gaps||f.dropped_frames!=dropped;
        if(!restart&&f.end_frame==last)return;
        const uint64_t delta=restart?0:f.end_frame-last;
        const uint64_t hold=uint64_t(f.rate)*3/2;
        project(f,plot_points,[&](unsigned i,double,double mag){
            auto& p=points[i];
            const double value=plot_level(mag);
            if(restart){p={value,value,0};return;}
            const auto held=std::min(delta,hold-p.age);
            p.age+=held;
            // Hold each point for 1.5 s, then fall at 12 dB/s. Never
            // decay below the current spectrum or re-arm on a repaint.
            p.peak-=.12*double(delta-held)/f.rate;
            p.live=value;
            if(value>=p.peak){p.peak=value;p.age=0;}
        });
        last=f.end_frame;rate=f.rate;size=f.fft_size;gaps=f.gaps;dropped=f.dropped_frames;
    }
};
}
