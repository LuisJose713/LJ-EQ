#pragma once
#include <array>
#include <algorithm>
#include <cmath>
#include <cstddef>
namespace ljeq {
// Integer-sample acoustic distance compensation, 343 m/s reference speed.
// No fractional interpolation or room calibration. Configure/reset quiescent.
class SpeakerAlignment {
    static constexpr std::size_t capacity=5761;
    std::array<std::array<float,capacity>,3> history{};
    std::array<unsigned,3> delays{};
    std::size_t head=0;
public:
    bool configure(double rate,const std::array<double,3>& metres) noexcept {
        if(!std::isfinite(rate)||rate<44100||rate>192000)return false;
        for(double m:metres)if(!std::isfinite(m)||m<0||m>10)return false;
        const double far=*std::max_element(metres.begin(),metres.end());
        std::array<unsigned,3> next{};
        for(unsigned c=0;c<3;++c){next[c]=static_cast<unsigned>(std::lround((far-metres[c])*rate/343.));if(next[c]>=capacity)return false;}
        delays=next;reset();return true;
    }
    void reset() noexcept {history={};head=0;}
    std::array<unsigned,3> delay_frames() const noexcept {return delays;}
    std::array<float,3> process(std::array<float,3> pcm) noexcept {
        for(unsigned c=0;c<3;++c){
            history[c][head]=pcm[c];
            const auto read=head>=delays[c]?head-delays[c]:head+capacity-delays[c];
            pcm[c]=history[c][read];
        }
        if(++head==capacity)head=0;
        return pcm;
    }
};
}
