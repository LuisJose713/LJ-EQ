#pragma once
#include <algorithm>
#include <array>
#include <cmath>
#include <span>
namespace ljeq {
// Display peak magnitudes only; never infer energy, clipping or genre.
inline constexpr unsigned advisor_bins=96;
struct SpectrumAdvice {double left_db=-100,right_db=-100,lo_hz=0,hi_hz=0;bool signal=false;};
inline bool spectrum_advice(std::span<const float> left,std::span<const float> right,SpectrumAdvice& out) noexcept {
    if(left.size()!=advisor_bins||right.size()!=advisor_bins)return false;
    SpectrumAdvice next{};unsigned strongest=0;double peak=-100;
    for(unsigned i=0;i<advisor_bins;++i){
        const double l=left[i],r=right[i];
        if(!std::isfinite(l)||!std::isfinite(r)||l< -100||r< -100||l>12||r>12)return false;
        next.left_db=std::max(next.left_db,l);next.right_db=std::max(next.right_db,r);
        const double value=std::max(l,r);if(value>peak){peak=value;strongest=i;}
    }
    next.signal=peak> -80;
    if(next.signal){next.lo_hz=20*std::pow(1000.,double(strongest)/advisor_bins);next.hi_hz=20*std::pow(1000.,double(strongest+1)/advisor_bins);}
    out=next;return true;
}
// Match the macOS peak-display projection; omit DC. Reject invalid source
// magnitudes instead of treating missing/invalid samples as silence.
inline bool spectrum_advice_linear(std::span<const float> l,std::span<const float> r,unsigned fft,unsigned rate,SpectrumAdvice& out) noexcept {
    if(rate<44100||rate>192000||fft<1024||fft>8192||(fft&(fft-1))||l.size()!=fft/2+1||r.size()!=l.size())return false;
    for(unsigned k=1;k<l.size();++k)if(!std::isfinite(l[k])||!std::isfinite(r[k])||l[k]<0||r[k]<0)return false;
    std::array<float,advisor_bins> left{},right{};
    const auto db=[](float v){return v>0?std::clamp(20.f*std::log10(v),-100.f,12.f):-100.f;};
    const double scale=double(fft)/rate;const unsigned last_bin=fft/2;
    for(unsigned i=0;i<advisor_bins;++i){
        const double lo=20*std::pow(1000.,double(i)/advisor_bins),hi=20*std::pow(1000.,double(i+1)/advisor_bins);
        unsigned first=std::clamp(unsigned(std::ceil(lo*scale)),1u,last_bin),last=std::clamp(unsigned(std::floor(hi*scale)),1u,last_bin);
        if(first>last)first=last=std::clamp(unsigned(std::round(std::sqrt(lo*hi)*scale)),1u,last_bin);
        left[i]=right[i]=-100;
        for(unsigned k=first;k<=last;++k){left[i]=std::max(left[i],db(l[k]));right[i]=std::max(right[i],db(r[k]));}
    }
    return spectrum_advice(left,right,out);
}
}
