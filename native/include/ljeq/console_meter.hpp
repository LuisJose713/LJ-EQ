#pragma once
#include <algorithm>
#include <cmath>
namespace ljeq {
// Presentation only. A missing/invalid measurement is distinct from silence.
struct ConsoleMeter {bool valid=false,overload=false;double db=0;unsigned lit=0;};
inline ConsoleMeter console_meter(double db,bool available) noexcept {
    if(!available||std::isnan(db)||db==INFINITY)return {};
    return {true,db>=0,db,static_cast<unsigned>(std::ceil(std::clamp((db+60.)/60.,0.,1.)*40.))};
}
inline ConsoleMeter console_meter_linear(double peak,bool available) noexcept {
    if(!available||!std::isfinite(peak)||peak<0)return {};
    return console_meter(peak>0?20*std::log10(peak):-INFINITY,true);
}
}
