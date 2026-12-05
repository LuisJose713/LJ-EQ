#pragma once
#include <ljeq/crossover.hpp>
#include <ljeq/peak_limiter.hpp>
#include <ljeq/speaker_alignment.hpp>
#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
namespace ljeq {
// Logical 2.1 output bus; physical device mapping remains a host responsibility.
// Configuration and reset require quiescent processing. No allocation in process.
class BassManager {
public:
    struct Config {
        double cutoff_hz=80;
        std::array<double,3> trim_db{-6,-6,-6}; // L, R, sub
        std::array<unsigned,3> slots{0,1,2}; // explicit logical-to-output permutation
        double main_ceiling_db=-1,sub_ceiling_db=-1,release_ms=100;
        bool invert_sub=false;
        std::array<double,3> distance_m{0,0,0};
    };
    struct Frame {
        std::array<float,3> pcm{};
        double main_gain=1,sub_gain=1;
    };
private:
    Crossover crossover;
    SpeakerAlignment alignment;
    PeakLimiter main_limiter,sub_limiter;
    Config config{};
    std::array<double,3> trim{};
    double rate=0;
    bool ready=false;
    static bool in_range(double v,double lo,double hi) noexcept {
        return std::isfinite(v)&&v>=lo&&v<=hi;
    }
public:
    bool configure(double sample_rate,const Config& c) noexcept {
        unsigned seen=0;
        for(unsigned slot:c.slots){if(slot>=3||(seen&(1u<<slot)))return false;seen|=1u<<slot;}
        for(double v:c.trim_db)if(!in_range(v,-24,6))return false;
        Crossover next;PeakLimiter ml,sl;
        if(!next.configure(sample_rate,c.cutoff_hz)||
           !ml.configure(sample_rate,true,c.main_ceiling_db,c.release_ms)||
           !sl.configure(sample_rate,true,c.sub_ceiling_db,c.release_ms))return false;
        if(!alignment.configure(sample_rate,c.distance_m))return false;
        crossover=next;main_limiter=ml;sub_limiter=sl;config=c;rate=sample_rate;
        for(unsigned i=0;i<3;++i)trim[i]=std::pow(10.,c.trim_db[i]/20.);
        ready=true;return true;
    }
    bool reset() noexcept {return ready&&configure(rate,config);}
    std::array<unsigned,3> delay_frames() const noexcept {return alignment.delay_frames();}
    Frame process(float left,float right) noexcept {
        Frame out{};if(!ready)return out;
        // Normalized PCM input; reject nonfinite values and bound extreme finite input.
        const auto clean=[](float v){return std::isfinite(v)?std::clamp(double(v),-16.,16.):0.;};
        auto split=crossover.process(clean(left),clean(right));
        double l=split.main[0]*trim[0],r=split.main[1]*trim[1];
        // Average, not sum: correlated bass has unity gain before sub trim.
        double sub=(split.bass[0]+split.bass[1])*.5*trim[2]*(config.invert_sub?-1.:1.);
        double dummy=sub;main_limiter.process(l,r);sub_limiter.process(sub,dummy);
        const auto aligned=alignment.process({static_cast<float>(l),static_cast<float>(r),static_cast<float>(sub)});
        for(unsigned c=0;c<3;++c)out.pcm[config.slots[c]]=aligned[c];
        out.main_gain=main_limiter.current_gain();out.sub_gain=sub_limiter.current_gain();return out;
    }
};
}
