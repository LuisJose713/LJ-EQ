#pragma once
#include <array>
#include <algorithm>
#include <cmath>
#include <complex>
#include <cstddef>
#include <numbers>
#include <span>
namespace ljeq {
// Worker-owned radix-2 spectrum. Do not execute FFT on the audio callback.
// Periodic Hann window, coherent amplitude normalization, linear peak units.
class Spectrum {
public:
    static constexpr unsigned max_size=8192,max_bins=max_size/2+1;
    struct Frame {
        unsigned size=0,rate=0,bins=0;
        std::array<float,max_bins> left{},right{};
    };
private:
    unsigned n=0,rate=0;
    std::array<double,max_size> window{};
    std::array<unsigned,max_size> reverse{};
    std::array<std::complex<double>,max_size/2> twiddle{};
    std::array<std::complex<double>,max_size> work{};
    void channel(std::span<const float> pcm,unsigned channels,unsigned c,std::array<float,max_bins>& out) noexcept {
        for(unsigned i=0;i<n;++i){double x=pcm[i*channels+c];work[reverse[i]]=(std::isfinite(x)?x:0.)*window[i];}
        for(unsigned width=2;width<=n;width*=2){const unsigned half=width/2,step=n/width;
            for(unsigned start=0;start<n;start+=width)for(unsigned j=0;j<half;++j){const auto a=work[start+j],b=work[start+j+half]*twiddle[j*step];work[start+j]=a+b;work[start+j+half]=a-b;}}
        for(unsigned k=0;k<=n/2;++k)out[k]=static_cast<float>(std::abs(work[k])*(k==0||k==n/2?2.:4.)/n);
        std::fill(out.begin()+n/2+1,out.end(),0.f);
    }
public:
    bool configure(unsigned sample_rate,unsigned size) noexcept {
        if(sample_rate<44100||sample_rate>192000||size<1024||size>max_size||(size&(size-1)))return false;
        n=size;rate=sample_rate;
        for(unsigned i=0;i<n;++i){window[i]=.5-.5*std::cos(2*std::numbers::pi*i/n);unsigned x=i,y=0;for(unsigned j=n;j>1;j>>=1){y=(y<<1)|(x&1u);x>>=1;}reverse[i]=y;}
        for(unsigned i=0;i<n/2;++i)twiddle[i]=std::polar(1.,-2*std::numbers::pi*i/n);
        return true;
    }
    // Exact N-frame window; caller supplies PCM copied from audio thread.
    bool analyze(std::span<const float> pcm,unsigned channels,Frame& out) noexcept {
        if(!n||(channels!=1&&channels!=2)||pcm.size()!=std::size_t(n)*channels)return false;
        channel(pcm,channels,0,out.left);
        if(channels==2)channel(pcm,channels,1,out.right);else out.right=out.left;
        out.size=n;out.rate=rate;out.bins=n/2+1;return true;
    }
};
}
