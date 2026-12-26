#pragma once
#include <ljeq/advanced_profile.hpp>
#include <ljeq/band_audition.hpp>
#include <iomanip>
#include <locale>
#include <sstream>
#include <string_view>

namespace ljeq {
enum class ApoStage { post_mix, pre_mix };
inline constexpr const char* stage_name(ApoStage stage) noexcept {return stage==ApoStage::pre_mix?"pre-mix":"post-mix";}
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
// Equalizer APO builds its biquads at the actual processing rate.
inline double apo_band_q(const ljeq_band_v1& b) noexcept {
    if(b.kind==LJEQ_BELL)return b.q;
    const double a=std::pow(10.,b.gain_db/40.);
    return 1./std::sqrt((a+1./a)*(1./b.slope-1.)+2.);
}
inline std::string audition_profile(const ljeq_band_v1& band,unsigned rate,unsigned channels,std::string_view guid,ApoStage stage=ApoStage::post_mix){
    Prepared p{};
    if(!endpoint_guid(guid)||(channels!=1&&channels!=2)||!prepare_audition(band,rate,p))return {};
    std::ostringstream out;out.imbue(std::locale::classic());
    out<<std::fixed<<std::setprecision(12)<<system_profile_header<<"Device: "<<guid<<"\r\nStage: "<<stage_name(stage)<<"\r\nChannel: all\r\n"
       <<"Preamp: -12 dB\r\nIf: sampleRate > "<<2*band.hz<<"\r\nFilter: ON "
       <<(band.kind==LJEQ_BELL?"BP":band.kind==LJEQ_LOW?"LP":"HP")<<" Fc "<<band.hz<<" Hz";
    if(band.kind==LJEQ_BELL)out<<" Q "<<band.q;
    out<<"\r\nEndIf:\r\n";return out.str();
}
inline std::string system_profile(const ljeq_settings_v1& settings,unsigned rate,unsigned channels,std::string_view guid,ApoStage stage=ApoStage::post_mix,double trim=0){
    if(!std::isfinite(trim)||trim<0)return {};
    Prepared p{};
    if(!endpoint_guid(guid)||(channels!=1&&channels!=2)||!EditorModel::coefficients(settings,rate,p))return {};
    std::ostringstream out;
    out.imbue(std::locale::classic());
    out<<std::fixed<<std::setprecision(12)<<system_profile_header<<"Device: "<<guid<<"\r\nStage: "<<stage_name(stage)<<"\r\nChannel: all\r\n";
    if(!settings.bypass){
        if(settings.preamp_db!=trim)out<<"Preamp: "<<(settings.preamp_db-trim)<<" dB\r\n";
        for(unsigned i=0;i<settings.count;++i){
            const auto& b=settings.bands[i];
            if(!b.enabled||b.gain_db==0)continue;
            out<<"If: sampleRate > "<<2*b.hz<<"\r\nFilter "<<i+1<<": ON "
               <<(b.kind==LJEQ_BELL?"PK":b.kind==LJEQ_LOW?"LSC":"HSC")
               <<" Fc "<<b.hz<<" Hz Gain "<<b.gain_db<<" dB Q "<<apo_band_q(b)<<"\r\nEndIf:\r\n";
        }
    }
    if(channels==2&&(settings.mode!=LJEQ_STEREO||settings.width!=100||settings.balance!=0)){
        out<<"If: inputChannelCount == 2 and outputChannelCount == 2\r\nCopy:";
        for(unsigned ch=0;ch<2;++ch)
            out<<(ch?" R=":" L=")<<p.stereo.route(ch,2,1,0)<<"*L+"<<p.stereo.route(ch,2,0,1)<<"*R";
        out<<"\r\nEndIf:\r\n";
    }
    return out.str();
}
inline std::string system_profile(const AdvancedProfile& profile,unsigned rate,unsigned channels,std::string_view guid,ApoStage stage=ApoStage::post_mix,double trim=0){
    if(!std::isfinite(trim)||trim<0)return {};
    if(!profile.domain)return system_profile(profile.first,rate,channels,guid,stage,trim);
    Prepared a{},b{};
    if(!endpoint_guid(guid)||channels!=2||(profile.domain!=LJEQ_EQ_LR&&profile.domain!=LJEQ_EQ_MS)||
       !AdvancedProfileCodec::neutral(profile.first)||!AdvancedProfileCodec::neutral(profile.second)||
       !EditorModel::coefficients(profile.first,rate,a)||!EditorModel::coefficients(profile.second,rate,b))return {};
    std::ostringstream out;out.imbue(std::locale::classic());
    out<<std::fixed<<std::setprecision(12)<<system_profile_header<<"Device: "<<guid<<"\r\nStage: "<<stage_name(stage)<<"\r\n"
       <<"If: inputChannelCount == 2 and outputChannelCount == 2\r\nChannel: all\r\n";
    if(profile.domain==LJEQ_EQ_MS)out<<"Copy: L=0.5*L+0.5*R R=0.5*L+-0.5*R\r\n";
    const auto emit=[&](const ljeq_settings_v1& settings,const char* channel){
        out<<"Channel: "<<channel<<"\r\n";
        if(settings.bypass)return;
        if(settings.preamp_db!=trim)out<<"Preamp: "<<(settings.preamp_db-trim)<<" dB\r\n";
        for(unsigned i=0;i<settings.count;++i){
            const auto& band=settings.bands[i];if(!band.enabled||band.gain_db==0)continue;
            out<<"If: sampleRate > "<<2*band.hz<<"\r\nFilter: ON "
               <<(band.kind==LJEQ_BELL?"PK":band.kind==LJEQ_LOW?"LSC":"HSC")
               <<" Fc "<<band.hz<<" Hz Gain "<<band.gain_db<<" dB Q "<<apo_band_q(band)<<"\r\nEndIf:\r\n";
        }
    };
    emit(profile.first,"L");emit(profile.second,"R");
    out<<"Channel: all\r\n";
    if(profile.domain==LJEQ_EQ_MS)out<<"Copy: L=L+R R=L+-1.0*R\r\n";
    out<<"EndIf:\r\n";return out.str();
}
// A rejected or disconnected route must replace the previous managed profile
// with neutral content, rather than leaving old endpoint filters in place.
inline std::string safe_system_profile(const AdvancedProfile& profile,unsigned rate,unsigned channels,std::string_view guid,ApoStage stage=ApoStage::post_mix,double trim=0){
    auto text=system_profile(profile,rate,channels,guid,stage,trim);
    return text.empty()?std::string(system_profile_header):std::move(text);
}
// A relative, temporary attenuation test. Do not replace the user profile,
// increase its gain, target every device, or include the diagnostic in autosave.
inline std::string diagnostic_profile(const AdvancedProfile& profile,unsigned rate,unsigned channels,std::string_view guid,ApoStage stage,double trim=0){
    auto text=system_profile(profile,rate,channels,guid,stage,trim);
    if(text.empty())return {};
    text+="Channel: all\r\n# LJ-EQ temporary audio verification\r\nPreamp: -18 dB\r\n";
    return text;
}
}
