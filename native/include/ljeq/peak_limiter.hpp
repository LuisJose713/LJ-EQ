#pragma once
#include <algorithm>
#include <cmath>
namespace ljeq {
// Stereo-linked sample-peak safety limiter, zero lookahead. Instant gain
// reduction; exponential release. Not a true-peak limiter or mastering limiter.
// Configure only on a quiescent engine; process uses one audio-thread owner.
class PeakLimiter {
    double ceiling=1,release=0,gain=1;
    bool enabled=false;
public:
    bool configure(double rate,bool on,double ceiling_db,double release_ms) noexcept {
        if(!std::isfinite(rate)||rate<44100||rate>192000||!std::isfinite(ceiling_db)||ceiling_db< -12||ceiling_db>0||!std::isfinite(release_ms)||release_ms<10||release_ms>1000)return false;
        ceiling=std::pow(10.,ceiling_db/20.);
        release=-std::expm1(-1./(rate*release_ms*.001));
        gain=1;enabled=on;return true;
    }
    bool active() const noexcept {return enabled;}
    double current_gain() const noexcept {return enabled?gain:1.;}
    // Inputs have already been sanitized by the engine. No allocation or I/O.
    void process(double& left,double& right) noexcept {
        if(!enabled)return;
        const double peak=std::max(std::abs(left),std::abs(right));
        const double target=peak>ceiling?ceiling/peak:1.;
        gain=std::min(target,gain+(1.-gain)*release);
        left*=gain;right*=gain;
    }
};
}
