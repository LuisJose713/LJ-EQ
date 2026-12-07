#pragma once
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <span>
namespace ljeq::macos {
// Finite, low-level channel identification tone. No input or EQ.
class ChannelTone {
    unsigned rate_=0,channels_=0,slot_=0;
    std::uint64_t position_=0,total_=0,ramp_=0;
    double frequency_=0;
public:
    bool prepare(unsigned rate,unsigned channels,unsigned slot,bool bass)noexcept{
        if(rate_||rate<44100||rate>192000||channels<2||channels>6||slot>=channels)return false;
        rate_=rate;channels_=channels;slot_=slot;frequency_=bass?60.:440.;
        total_=rate; ramp_=rate/20;return true;
    }
    bool done()const noexcept{return total_&&position_>=total_;}
    std::uint64_t emitted_frames()const noexcept{return position_;}
    float next()noexcept{
        if(!rate_||done())return 0;
        const auto i=position_++;
        const double envelope=std::min({1.,double(i)/ramp_,double(total_-1-i)/ramp_});
        // -40 dBFS peak; 50 ms fade at each end. Not a volume calibration.
        return static_cast<float>(.01*envelope*std::sin(6.2831853071795864769*frequency_*double(i)/rate_));
    }
    bool render(std::span<float> pcm,unsigned frames)noexcept{
        if(!rate_||frames>8192||pcm.size()!=std::size_t(frames)*channels_)return false;
        std::fill(pcm.begin(),pcm.end(),0.f);
        for(unsigned i=0;i<frames;++i)pcm[std::size_t(i)*channels_+slot_]=next();
        return true;
    }
};
}
