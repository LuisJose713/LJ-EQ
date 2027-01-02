#pragma once
#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <numbers>
#include <limits>
#include <span>
#include <stdexcept>

namespace ljeq {
// Experimental asynchronous correction for two independent nominally equal clocks.
// One worker owns push/render. Construct off the audio thread. No dynamic allocation
// or locks in push/render. Do not use in a single-clock APO or claim bit-perfect.
template<std::size_t Channels, std::size_t Capacity=16384, bool SeparateReserve=false>
class DriftResampler {
    static_assert(Channels==1||Channels==2);
    static_assert(Capacity>=1024&&(Capacity&(Capacity-1))==0);
    static constexpr std::size_t taps=48,phases=256;
    static constexpr std::size_t correction_divisor=1000;
    static constexpr double max_correction=1./correction_divisor;
    std::array<std::array<double,taps>,phases+1> table{};
    // A live bridge needs the same burst capacity even with a larger
    // priming reserve. Round storage up to keep power-of-two addressing.
    // Only the requested reserve (at most Capacity/2) can be occupied.
    static constexpr auto ring_size=SeparateReserve?2*Capacity:Capacity;
    std::array<float,ring_size*Channels> ring{};
    std::size_t head=0,count=0,target;
    double fraction=0,correction=0;
    bool primed=false;
    std::uint64_t dropped=0,missing=0;
public:
    static constexpr std::size_t max_target=Capacity/2;
    // A render needs a complete FIR window even for its last sample. Reserve
    // the unused tail plus the largest extra step for a fractional start
    // and the fastest permitted input clock. Argument is one bounded block.
    static constexpr std::size_t required_input(std::size_t frames) noexcept {
        return frames ? frames+(taps-1)+(frames+correction_divisor-1)/correction_divisor : 0;
    }
    struct Stats {std::size_t queued_frames;double correction_ppm;std::uint64_t dropped_frames,missing_frames;bool primed;};
    explicit DriftResampler(std::size_t target_frames):target(target_frames){
        if(target<taps*2||target>max_target)throw std::invalid_argument("drift buffer target");
        for(std::size_t p=0;p<=phases;++p){
            const double frac=double(p)/phases;double sum=0;
            for(std::size_t k=0;k<taps;++k){
                const double x=double(k)-double(taps/2-1)-frac;
                const double a=.94*std::numbers::pi*x;
                const double sinc=std::abs(a)<1e-12?.94:.94*std::sin(a)/a;
                const double w=.42-.5*std::cos(2*std::numbers::pi*k/(taps-1))+.08*std::cos(4*std::numbers::pi*k/(taps-1));
                table[p][k]=sinc*w;sum+=table[p][k];
            }
            for(auto& v:table[p])v/=sum;
        }
    }
    std::size_t push(std::span<const float> input,std::size_t frames) noexcept {
        if(frames>input.size()/Channels)return 0;
        const auto limit=Capacity+(SeparateReserve?target:0);
        const auto n=std::min(frames,limit-count);
        for(std::size_t f=0;f<n;++f)for(std::size_t c=0;c<Channels;++c){const float v=input[f*Channels+c];ring[((head+count+f)&(ring_size-1))*Channels+c]=std::isfinite(v)?v:0.f;}
        count+=n;dropped+=frames-n;return n;
    }
    // Returns real output frames; all remaining samples are explicitly silent.
    // At startup/after underrun, refill before resuming. Queue correction is bounded to +/-1000 ppm.
    std::size_t render(std::span<float> output,std::size_t frames) noexcept {
        if(frames>output.size()/Channels||frames>Capacity/2)return 0;
        if(!frames)return 0;
        if(!primed&&count>=target+frames){primed=true;fraction=0;correction=0;}
        std::size_t n=0;
        if(primed){
            const double error=double(count)-double(frames)-double(target);
            const double desired=std::clamp(error*4e-6,-max_correction,max_correction);
            correction+=.05*(desired-correction);
            for(;n<frames&&count>=taps;++n){
                const double position=fraction*phases;
                const auto p=std::min<std::size_t>(static_cast<std::size_t>(position),phases-1);
                const double mix=position-p;
                std::array<double,Channels> acc{};
                for(std::size_t k=0;k<taps;++k){
                    const double coeff=table[p][k]+mix*(table[p+1][k]-table[p][k]);
                    const auto at=((head+k)&(ring_size-1))*Channels;
                    for(std::size_t c=0;c<Channels;++c)acc[c]+=coeff*ring[at+c];
                }
                // Preserve normal headroom but never overflow finite float PCM.
                constexpr double pcm_max=std::numeric_limits<float>::max();
                for(std::size_t c=0;c<Channels;++c)
                    output[n*Channels+c]=static_cast<float>(std::clamp(acc[c],-pcm_max,pcm_max));
                fraction+=1+correction;
                const auto step=static_cast<std::size_t>(fraction);fraction-=step;
                head=(head+step)&(ring_size-1);count-=step;
            }
        }
        if(n<frames){std::fill_n(output.data()+n*Channels,(frames-n)*Channels,0.f);missing+=frames-n;primed=false;}
        return n;
    }
    Stats stats() const noexcept {return {count,correction*1e6,dropped,missing,primed};}
};
}
