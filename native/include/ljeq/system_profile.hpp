#pragma once
#include <ljeq/editor_model.hpp>
#include <iomanip>
#include <locale>
#include <sstream>
#include <string_view>

namespace ljeq {
inline constexpr std::string_view system_profile_header="# LJ-EQ Studio managed output profile\r\n";
inline bool endpoint_guid(std::string_view value) noexcept {
    if(value.size()!=38||value.front()!='{'||value.back()!='}')return false;
    for(std::size_t i=1;i<37;++i){
        const char c=value[i];
        if(i==9||i==14||i==19||i==24){if(c!='-')return false;}
        else if(!((c>='0'&&c<='9')||(c>='a'&&c<='f')||(c>='A'&&c<='F')))return false;
    }
    return true;
}
// Equalizer APO runs these exact native biquads in the Windows playback chain.
// No decoded audio is played back by Studio in this mode.
inline std::string system_profile(const ljeq_settings_v1& settings,unsigned rate,unsigned channels,std::string_view guid){
    Prepared p{};
    if(!endpoint_guid(guid)||(channels!=1&&channels!=2)||!EditorModel::coefficients(settings,rate,p))return {};
    std::ostringstream out;
    out.imbue(std::locale::classic());
    out<<std::setprecision(17)<<system_profile_header<<"Device: "<<guid<<"\r\nStage: post-mix\r\n"
       <<"If: sampleRate == "<<rate<<" and inputChannelCount == "<<channels<<"\r\nChannel: all\r\n";
    if(!settings.bypass&&settings.preamp_db!=0)out<<"Preamp: "<<settings.preamp_db<<" dB\r\n";
    for(unsigned i=0;i<p.count;++i){
        const auto& c=p.stages[i];if(c==Coeff{})continue;
        out<<"Filter "<<i+1<<": ON IIR Order 2 Coefficients "<<c.b0<<' '<<c.b1<<' '<<c.b2<<" 1 "<<c.a1<<' '<<c.a2<<"\r\n";
    }
    if(channels==2&&(settings.mode!=LJEQ_STEREO||settings.width!=100||settings.balance!=0)){
        out<<"Copy:";
        for(unsigned ch=0;ch<2;++ch)
            out<<(ch?" R=":" L=")<<p.stereo.route(ch,2,1,0)<<"*L+"<<p.stereo.route(ch,2,0,1)<<"*R";
        out<<"\r\n";
    }
    out<<"EndIf:\r\n";
    return out.str();
}
}
