#pragma once
#include <ljeq/api.h>
#include <ljeq/console_meter.hpp>
#include <array>
#include <cstdint>

namespace ljeq::analysis {
// UI time only. These maxima describe observed snapshots, not a second
// measurement path or sample-exact history of intervening audio blocks.
struct Channel {
    double rms=0, smooth=0, peak=-INFINITY, held=-INFINITY;
    std::uint64_t last_peak=0;
    bool valid=false;

    void observe(double amplitude,double mean,std::uint64_t time,std::uint64_t previous) noexcept {
        const auto measured=console_meter_linear(amplitude,true);
        if(!measured.valid||!std::isfinite(mean)||mean<0){*this={};return;}
        rms=mean;
        // Approximate VU display: first-order smoothing of the block RMS,
        // reaching 90% of a step in 300 ms. Numeric RMS is unsmoothed.
        smooth=valid?smooth+(mean-smooth)*(-std::expm1(-double(time-previous)*std::log(10.)/300.)):mean;
        peak=measured.db;
        if(!valid||peak>=held){held=peak;last_peak=time;}
        else if(time-last_peak>2000){
            const auto elapsed=std::min(time-previous,time-last_peak-2000);
            held-=18.*double(elapsed)/1000.;
            if(held<=peak){held=peak;last_peak=time;}
            if(held < -120)held=peak;
        }
        valid=true;
    }
};
struct Levels {
    std::array<Channel,2> channel{};
    std::uint64_t frames=0,time=0;
    void reset_peaks() noexcept {
        for(auto& c:channel){c.held=c.peak;c.last_peak=time;}
    }
    void observe(const ljeq_meter_v1& m,bool available,std::uint64_t now) noexcept {
        if(!available||!m.frames){*this={};return;}
        if(m.frames<frames||now<time)*this={};
        if(m.frames==frames)return;
        channel[0].observe(m.peak_l,m.rms_l,now,time);
        channel[1].observe(m.peak_r,m.rms_r,now,time);
        frames=m.frames;time=now;
    }
};

struct Range {double low,high;};
inline constexpr std::array<Range,4> bands{{{20,20000},{20,250},{250,4000},{4000,20000}}};
inline bool valid(const ljeq_spectrum_v1& f) noexcept {
    return f.fft_size>=1024&&f.fft_size<=2*(LJEQ_SPECTRUM_MAX_BINS-1)&&
        !(f.fft_size&(f.fft_size-1))&&f.rate>=44100&&f.rate<=192000&&
        f.bins==f.fft_size/2+1&&f.end_frame>=f.fft_size;
}
inline double magnitude(float x) noexcept {return std::isfinite(x)&&x>0?x:0.;}

// Zoom changes only the horizontal scale. Probe the nearest real FFT bin
// within the selected range, never an interpolated frequency or DC.
struct Axis {
    Range range;
    double step,span;
    unsigned first,last;
    Axis(const ljeq_spectrum_v1& f,Range r) noexcept :
        range(r),step(valid(f)?double(f.rate)/f.fft_size:0),span(std::log(r.high/r.low)),
        first(step?unsigned(std::ceil(r.low/step)):1),last(step?unsigned(std::floor(r.high/step)):0){}
    double fraction(double hz) const noexcept {return std::log(hz/range.low)/span;}
    double frequency(double pos) const noexcept {return range.low*std::exp(span*std::clamp(pos,0.,1.));}
    unsigned nearest(double pos) const noexcept {
        return step?std::clamp(unsigned(std::round(frequency(pos)/step)),first,last):0;
    }
    unsigned strongest(const ljeq_spectrum_v1& f,unsigned channels=3) const noexcept {
        double highest=0;unsigned result=0;
        for(unsigned i=first;i<=last;++i){
            const auto a=std::max(channels&1?magnitude(f.left[i]):0.,channels&2?magnitude(f.right[i]):0.);
            if(a>highest){highest=a;result=i;}
        }
        return result;
    }
};

// Preserve narrow treble peaks between the main EQ graph's logarithmic
// samples. Use interpolation only where multiple points share one FFT bin.
template<class Point>
void project(const ljeq_spectrum_v1& f,unsigned points,Point emit){
    if(!valid(f)||points<2)return;
    const Axis axis(f,bands[0]);
    const auto amplitude=[&](unsigned i){return std::max(magnitude(f.left[i]),magnitude(f.right[i]));};
    unsigned bin=axis.first;
    for(unsigned k=0;k<points;++k){
        const double hz=axis.frequency(double(k)/(points-1));
        const double edge=axis.frequency((k+.5)/(points-1));
        const double index=hz/axis.step;
        const unsigned j=unsigned(index);
        double value=std::lerp(amplitude(j),amplitude(j+1),index-j);
        while(bin<=axis.last&&bin*axis.step<=edge)value=std::max(value,amplitude(bin++));
        emit(k,hz,value);
    }
}
}
