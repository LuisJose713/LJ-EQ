#pragma once
#include <algorithm>
#include <cmath>
namespace ljeq {
// UI mapping only; the editor still validates the actual filter settings.
enum class DialKind { frequency, gain, quality, slope };
inline constexpr int dial_ticks=1000;
// El desplazamiento se mide desde el inicio del gesto. Con Mayús, un
// píxel lógico equivale a un paso, independientemente de la escala de Windows.
inline int dial_drag_tick(int start,int delta_y,unsigned dpi,bool fine) noexcept {
    const double dip=double(delta_y)*96./(dpi?dpi:96);
    const double tick=start+dip*(fine?1.:dial_ticks/180.);
    return static_cast<int>(std::lround(std::clamp(tick,0.,double(dial_ticks))));
}
inline double dial_value(DialKind kind,int tick) noexcept {
    const double u=std::clamp(tick,0,dial_ticks)/double(dial_ticks);
    switch(kind){
    case DialKind::frequency:return std::clamp(20.*std::pow(1000.,u),20.,20000.);
    case DialKind::gain:return -24.+48.*u;
    case DialKind::quality:return std::clamp(.25*std::pow(40.,u),.25,10.);
    case DialKind::slope:return .1+.9*u;
    }
    return 0.;
}
inline int dial_position(DialKind kind,double value) noexcept {
    if(!std::isfinite(value))return 0;
    double u=0;
    switch(kind){
    case DialKind::frequency:u=std::log(std::clamp(value,20.,20000.)/20.)/std::log(1000.);break;
    case DialKind::gain:u=(std::clamp(value,-24.,24.)+24.)/48.;break;
    case DialKind::quality:u=std::log(std::clamp(value,.25,10.)/.25)/std::log(40.);break;
    case DialKind::slope:u=(std::clamp(value,.1,1.)-.1)/.9;break;
    }
    return static_cast<int>(std::lround(std::clamp(u,0.,1.)*dial_ticks));
}
}
