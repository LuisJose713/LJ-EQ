#pragma once
#include <ljeq/api.h>
#include <algorithm>
#include <array>
#include <cmath>
#include <locale>
#include <sstream>
#include <string>
#include <string_view>

namespace ljeq {
// Control-thread preview only: never changes the active engine or a saved profile.
// The legacy preview remains PK-only. AutoEQ opts into representable shelves.
struct CalibrationBand {
    double hz=1000,gain_db=0,q=1;
    bool enabled=true;
    unsigned kind=LJEQ_BELL;
    double slope=.85;
};
struct CalibrationDraft {
    std::array<CalibrationBand,LJEQ_MAX_BANDS> bands{};
    unsigned count=0;
    double preamp_db=0;
    bool has_preamp=false;
};
enum class CalibrationError { ok, size, syntax, unsupported, range, duplicate, too_many, empty, fit, headroom };
struct CalibrationResult { CalibrationError error; unsigned line; };
inline CalibrationResult parse_calibration(std::string_view raw, CalibrationDraft& out,bool shelves=false) {
    if(raw.size()>16384)return {CalibrationError::size,0};
    if(raw.starts_with("\xef\xbb\xbf"))raw.remove_prefix(3);
    CalibrationDraft draft{};
    unsigned line=0, seen=0;
    const auto trim=[](std::string_view v){
        const auto first=v.find_first_not_of(" \t\r");
        if(first==v.npos)return std::string_view{};
        return v.substr(first,v.find_last_not_of(" \t\r")-first+1);
    };
    while(!raw.empty()){
        ++line;
        const auto end=raw.find('\n');
        auto row=trim(raw.substr(0,end));
        raw=end==raw.npos?std::string_view{}:raw.substr(end+1);
        if(row.empty()||row.starts_with('#'))continue;
        const auto colon=row.find(':');
        if(colon==row.npos)return {CalibrationError::unsupported,line};
        const auto key=trim(row.substr(0,colon));
        std::istringstream in{std::string(trim(row.substr(colon+1)))};
        in.imbue(std::locale::classic());
        std::string a,b,c,d,e,f,g,extra;
        if(key=="Preamp"){
            if(draft.has_preamp)return {CalibrationError::duplicate,line};
            if(!(in>>draft.preamp_db>>a)||a!="dB"||(in>>extra))return {CalibrationError::syntax,line};
            if(!std::isfinite(draft.preamp_db)||draft.preamp_db< -24||draft.preamp_db>0)return {CalibrationError::range,line};
            draft.has_preamp=true;continue;
        }
        if(!key.starts_with("Filter "))return {CalibrationError::unsupported,line};
        std::istringstream index{std::string(key.substr(7))};
        index.imbue(std::locale::classic());
        unsigned slot=0;
        if(!(index>>slot)||(index>>extra)||slot<1||slot>LJEQ_MAX_BANDS)return {CalibrationError::range,line};
        const unsigned bit=1u<<(slot-1);
        if(seen&bit)return {CalibrationError::duplicate,line};
        if(draft.count==draft.bands.size())return {CalibrationError::too_many,line};
        CalibrationBand band{};
        if(!(in>>a>>b)||(a!="ON"&&a!="OFF"))return {CalibrationError::syntax,line};
        if(shelves&&b=="LSC")band.kind=LJEQ_LOW;
        else if(shelves&&b=="HSC")band.kind=LJEQ_HIGH;
        else if(b!="PK")return {CalibrationError::unsupported,line};
        if(!(in>>c>>band.hz>>d>>e>>band.gain_db>>f>>g>>band.q)||(in>>extra)||c!="Fc"||d!="Hz"||e!="Gain"||f!="dB"||g!="Q")return {CalibrationError::syntax,line};
        if(!std::isfinite(band.hz)||band.hz<20||band.hz>20000||!std::isfinite(band.gain_db)||std::abs(band.gain_db)>24||!std::isfinite(band.q)||band.q<.25||band.q>10)return {CalibrationError::range,line};
        if(band.kind!=LJEQ_BELL){
            // Convert the shelf's Q to the slope parameter used by prepare().
            // Reject a resonant shelf outside the editor's actual range.
            const auto amp=std::pow(10.,band.gain_db/40.);
            const auto slope=(amp+1/amp)/(amp+1/amp+1/(band.q*band.q)-2);
            if(!std::isfinite(slope)||slope<.1||slope>1.000001)return {CalibrationError::range,line};
            band.slope=std::min(1.,slope);
        }
        band.enabled=a=="ON";
        draft.bands[draft.count++]=band;seen|=bit;
    }
    if(!draft.count)return {CalibrationError::empty,line};
    out=draft;return {CalibrationError::ok,0};
}
}
