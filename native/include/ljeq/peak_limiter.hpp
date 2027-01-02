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
    // Releasing between equal bass crests amplitude-modulates the signal.
    // Track minima of the required gain, independently of the applied gain.
    // A single transient keeps the original exponential release.
    double previous=1,last_crest=1;
    unsigned shortest=0,longest=0,elapsed=0,hold=0;
    bool attacking=false;
    void follow_crests(double target) noexcept {
        constexpr double tolerance=.00025;
        if(elapsed<=longest)++elapsed;
        if(attacking&&target>previous){
            // The preceding frame was a crest. Bridge only the measured
            // half-cycle (20..200 Hz), allowing two frames of sampling jitter.
            // Never prolong a deeper reduction left by an unrelated transient.
            if(elapsed>=shortest&&elapsed<=longest&&last_crest<1.&&
               std::abs(previous-last_crest)<=tolerance*previous&&
               gain>=previous*(1.-tolerance))
                hold=elapsed+2;
            last_crest=previous;elapsed=0;
        }
        if(target<gain*(1.-tolerance))hold=0;
        if(target!=previous)attacking=target<previous;
        previous=target;
    }
public:
    bool configure(double rate,bool on,double ceiling_db,double release_ms) noexcept {
        if(!std::isfinite(rate)||rate<44100||rate>192000||!std::isfinite(ceiling_db)||ceiling_db< -12||ceiling_db>0||!std::isfinite(release_ms)||release_ms<10||release_ms>1000)return false;
        ceiling=std::pow(10.,ceiling_db/20.);
        release=-std::expm1(-1./(rate*release_ms*.001));
        shortest=static_cast<unsigned>(rate*.0025);
        longest=static_cast<unsigned>(std::ceil(rate*.025))+1;
        previous=last_crest=gain=1.;elapsed=longest+1;hold=0;attacking=false;
        enabled=on;return true;
    }
    bool active() const noexcept {return enabled;}
    double current_gain() const noexcept {return enabled?gain:1.;}
    // Inputs have already been sanitized by the engine. No allocation or I/O.
    void process(double& left,double& right) noexcept {
        if(!enabled)return;
        const double peak=std::max(std::abs(left),std::abs(right));
        const double target=peak>ceiling?ceiling/peak:1.;
        if(target==1.&&gain==1.)return;
        follow_crests(target);
        if(hold){--hold;gain=std::min(target,gain);}
        else gain=std::min(target,gain+(1.-gain)*release);
        left*=gain;right*=gain;
    }
};
}
