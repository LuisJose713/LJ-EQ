#pragma once
#include <ljeq/wave_format.hpp>
#include <ljeq/spatial_room.hpp>
#include <ljeq/api.h>
#include <algorithm>
#include <array>
#include <cmath>
#include <numbers>
#include <span>

namespace ljeq {
// The capture worker owns the decoder, including history. Allocate it before
// starting the stream. The stereo bus continues through the EQ and limiter.
class SurroundCapture {
    WaveFormat format;
    std::array<float,6*LJEQ_MAX_BLOCK_FRAMES> decoded{};
    using Frame=std::array<double,4>;
    std::array<Frame,256> history{};
    Frame shadow{};
    unsigned cursor=0,filled=0,front_delay,rear_delay;
    double low=0,front=0,rear=0,bass_alpha,ear_alpha,step;
public:
    explicit SurroundCapture(WaveFormat f) noexcept:format(f){
        const double rate=std::clamp(f.rate,44100u,192000u);
        front_delay=unsigned(rate*.00032+.5);
        rear_delay=unsigned(rate*(f.surround_mask==0x60f?.00065:.00054)+.5);
        bass_alpha=1.-std::exp(-2.*std::numbers::pi*120./rate);
        ear_alpha=1.-std::exp(-2.*std::numbers::pi*1700./rate);
        step=1./(.020*rate);
    }
    bool accepts(const WaveFormat& f)const noexcept {
        return format==f&&surround51(f)&&decode_wave_pcm(f,{}, {},0,true);
    }
    void reset() noexcept {
        cursor=filled=0;shadow={};low=0;front=rear=0;
    }
    bool render(std::span<const std::uint8_t> bytes,std::span<float> stereo,
                std::size_t frames,bool silent,RoomMix mix) noexcept {
        if(!accepts(format)||frames>LJEQ_MAX_BLOCK_FRAMES||frames>stereo.size()/2||!mix.valid())return false;
        if(silent)std::fill_n(decoded.data(),frames*6,0.f);
        else if(!decode_wave_pcm(format,bytes,decoded,frames,true))return false;
        for(std::size_t n=0;n<frames;++n){
            const auto* x=decoded.data()+6*n;
            front+=std::clamp(.01*mix.front-front,-step,step);
            rear+=std::clamp(.01*mix.rear-rear,-step,step);
            low+=bass_alpha*(x[3]-low);
            if(std::abs(low)<1.e-25)low=0;
            const double center=.25*x[2]+.12*low;
            const Frame speakers{x[0],x[1],x[4],x[5]};
            for(unsigned i=0;i<4;++i){
                const auto delay=i<2?front_delay:rear_delay;
                const double tap=filled<delay?0.:history[(cursor+256-delay)%256][i];
                shadow[i]+=ear_alpha*(tap-shadow[i]);
                if(std::abs(shadow[i])<1.e-25)shadow[i]=0;
            }
            history[cursor]=speakers;cursor=(cursor+1)%256;filled=std::min(256u,filled+1);
            // Constant sum of direct and far-ear gains. Center and filtered
            // LFE remain symmetric even at full spatial intensity.
            for(unsigned ch=0;ch<2;++ch){
                const double direct=speakers[ch],side=speakers[2+ch];
                stereo[2*n+ch]=float(center+.36*(direct+.22*front*(shadow[1-ch]-direct))
                    +.25*(side+.32*rear*(shadow[3-ch]-side)));
            }
        }
        return true;
    }
};
}
