#pragma once
#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
namespace ljeq {
// Experimental stereo-linked sample-peak lookahead limiter, not True Peak.
// Fixed storage; configure/reset only when the audio worker is quiescent.
class LookaheadLimiter {
    static constexpr std::size_t capacity=2048;
    std::array<std::array<double,2>,capacity> audio{};
    std::array<double,capacity*2> tree{};
    std::array<double,capacity> envelope{};
    std::size_t length=1,head=0;
    double ceiling=1,release=0,released=1,sum=1,gain=1;
    bool enabled=false;
public:
    bool configure(double rate,bool on,double ceiling_db,double release_ms,double lookahead_ms) noexcept {
        if(!std::isfinite(rate)||rate<44100||rate>192000||!std::isfinite(ceiling_db)||ceiling_db< -12||ceiling_db>0||!std::isfinite(release_ms)||release_ms<10||release_ms>1000||!std::isfinite(lookahead_ms)||lookahead_ms<1||lookahead_ms>10)return false;
        const auto delay=static_cast<std::size_t>(std::ceil(rate*lookahead_ms*.001));
        if(delay>=capacity)return false;
        length=on?delay+1:1;enabled=on;ceiling=std::pow(10.,ceiling_db/20.);release=-std::expm1(-1./(rate*release_ms*.001));reset();return true;
    }
    void reset() noexcept {audio={};tree={};envelope.fill(1.);head=0;released=gain=1;sum=double(length);}
    std::size_t delay_frames() const noexcept {return length-1;}
    double current_gain() const noexcept {return gain;}
    void process(double& left,double& right) noexcept {
        if(!std::isfinite(left))left=0;if(!std::isfinite(right))right=0;
        if(!enabled)return;
        audio[head]={left,right};
        // Fixed-depth maximum tree: exactly log2(capacity) parent updates.
        auto pos=capacity+head;tree[pos]=std::max(std::abs(left),std::abs(right));
        while(pos>1){pos/=2;tree[pos]=std::max(tree[pos*2],tree[pos*2+1]);}
        const double peak=tree[1],target=peak>ceiling?ceiling/peak:1.;
        released=std::min(target,released+(1.-released)*release);
        sum+=released-envelope[head];envelope[head]=released;
        if(++head==length)head=0;
        const auto delayed=audio[head];
        // Average of length consecutive window minima; each of those windows
        // contains this delayed sample. Final guard handles numerical drift.
        const double delayed_peak=std::max(std::abs(delayed[0]),std::abs(delayed[1]));
        gain=std::min(std::clamp(sum/double(length),0.,1.),delayed_peak>ceiling?ceiling/delayed_peak:1.);
        left=delayed[0]*gain;right=delayed[1]*gain;
    }
};
}
