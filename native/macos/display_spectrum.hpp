#pragma once
#include <ljeq/spectrum.hpp>
#include <cstdint>
namespace ljeq::macos {
inline constexpr unsigned display_bins=96;
inline constexpr float floor_db=-100.f;
struct DisplaySpectrum {
    std::array<float,display_bins> left{},right{};
};
// Logarithmic display buckets, maximum amplitude within each interval.
// At low frequencies narrower than one FFT bin, use nearest available bin.
// This is a display of peak amplitude in dBFS, not integrated band power.
inline bool display_spectrum(const Spectrum::Frame& f,DisplaySpectrum& out)noexcept{
    if(f.rate<44100||f.rate>192000||f.size<1024||f.size>Spectrum::max_size||
       (f.size&(f.size-1))||f.bins!=f.size/2+1)return false;
    DisplaySpectrum next{};
    const auto db=[](float x){
        return std::isfinite(x)&&x>0?std::clamp(20.f*std::log10(x),floor_db,12.f):floor_db;
    };
    const double scale=double(f.size)/f.rate;
    for(unsigned i=0;i<display_bins;++i){
        const double lo=20.*std::pow(1000.,double(i)/display_bins);
        const double hi=20.*std::pow(1000.,double(i+1)/display_bins);
        auto first=std::clamp(unsigned(std::ceil(lo*scale)),1u,f.bins-1);
        auto last=std::clamp(unsigned(std::floor(hi*scale)),1u,f.bins-1);
        if(first>last)first=last=std::clamp(unsigned(std::round(std::sqrt(lo*hi)*scale)),1u,f.bins-1);
        float l=floor_db,r=floor_db;
        for(unsigned k=first;k<=last;++k){l=std::max(l,db(f.left[k]));r=std::max(r,db(f.right[k]));}
        next.left[i]=l;next.right[i]=r;
    }
    out=next;return true;
}
}
