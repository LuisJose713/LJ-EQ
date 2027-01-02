#pragma once
#include <ljeq/api.h>
#include <cmath>
#include <span>
namespace ljeq {
// Approximate crossfeed by attenuating Side at low frequencies. With
// Hm=1 and Hs=H, direct transfer=(1+H)/2, opposite=(1-H)/2.
// Mono is unchanged; no explicit delay, HRTF, resampling or extra DSP bank.
struct CrossfeedPlan {unsigned slot=0,count=0;double hz=700,gain_db=-3,slope=.85;};
template<class Band>
inline bool plan_crossfeed(std::span<const Band> bands,unsigned level,CrossfeedPlan& out) noexcept {
    if(bands.size()<5||bands.size()>LJEQ_MAX_BANDS||level<1||level>3)return false;
    unsigned slot=static_cast<unsigned>(bands.size());
    // Reuse only a strictly neutral enabled filter; do not overwrite a
    // disabled filter that may hold a user's configuration. Prefer a new slot.
    if(bands.size()==LJEQ_MAX_BANDS){
        double distance=0;
        for(unsigned i=0;i<bands.size();++i){
            const auto& b=bands[i];
            // Never turn a cut or notch filter into a crossfeed shelf.
            if constexpr(requires{b.kind;})if(b.kind>LJEQ_HIGH)continue;
            if(b.enabled!=1||b.gain_db!=0||!std::isfinite(b.hz)||b.hz<20||b.hz>20000)continue;
            const double d=std::abs(std::log(b.hz/700.));
            if(slot==bands.size()||d<distance){slot=i;distance=d;}
        }
        if(slot==bands.size())return false;
    }
    out={slot,static_cast<unsigned>(bands.size()+(slot==bands.size()?1:0)),700.,-3.*level,.85};
    return true;
}
}
