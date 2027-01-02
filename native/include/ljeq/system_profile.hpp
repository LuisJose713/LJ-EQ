#pragma once
#include <ljeq/advanced_profile.hpp>
#include <ljeq/band_audition.hpp>
#include <algorithm>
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
    if(uses_q(b.kind))return b.q;
    const double a=std::pow(10.,b.gain_db/40.);
    return 1./std::sqrt((a+1./a)*(1./b.slope-1.)+2.);
}
inline std::string audition_profile(const ljeq_band_v1& band,unsigned rate,unsigned channels,std::string_view guid,ApoStage stage=ApoStage::post_mix){
    Prepared p{};
    if(!endpoint_guid(guid)||(channels!=1&&channels!=2)||!prepare_audition(band,rate,p))return {};
    std::ostringstream out;out.imbue(std::locale::classic());
    out<<std::fixed<<std::setprecision(12)<<system_profile_header<<"Device: "<<guid<<"\r\nStage: "<<stage_name(stage)<<"\r\nChannel: all\r\n"
       <<"Preamp: -12 dB\r\nIf: sampleRate > "<<2*band.hz<<"\r\nFilter: ON "
       <<(uses_q(band.kind)?"BP":band.kind==LJEQ_LOW?"LP":"HP")<<" Fc "<<band.hz<<" Hz";
    if(uses_q(band.kind))out<<" Q "<<band.q;
    out<<"\r\nEndIf:\r\n";return out.str();
}
inline void emit_apo_filter(std::ostringstream& out,const ljeq_band_v1& b,unsigned number=0){
    if(!b.enabled||(!fixed_gain(b.kind)&&b.gain_db==0))return;
    out<<"If: sampleRate > "<<2*b.hz<<"\r\n";
    for(unsigned j=0;j<(steep_cut(b.kind)?2u:1u);++j){
        out<<"Filter";
        if(number&&!j)out<<" "<<number;
        const char* type=high_pass(b.kind)?"HPQ":low_pass(b.kind)?"LPQ":b.kind==LJEQ_NOTCH?"NO":
            b.kind==LJEQ_BELL?"PK":b.kind==LJEQ_LOW?"LSC":"HSC";
        out<<": ON "<<type<<" Fc "<<b.hz<<" Hz";
        if(!fixed_gain(b.kind))out<<" Gain "<<b.gain_db<<" dB";
        out<<" Q "<<section_q(b.kind,apo_band_q(b),j)<<"\r\n";
    }
    out<<"EndIf:\r\n";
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
            emit_apo_filter(out,b,i+1);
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
            emit_apo_filter(out,settings.bands[i]);
        }
    };
    emit(profile.first,"L");emit(profile.second,"R");
    out<<"Channel: all\r\n";
    if(profile.domain==LJEQ_EQ_MS)out<<"Copy: L=L+R R=L+-1.0*R\r\n";
    out<<"EndIf:\r\n";return out.str();
}
// Temporary listening options. None of them is stored in the user's profile.
struct MonitorOptions {
    bool delta=false;      // Hear only what the equalizer changes.
    double match_db=0;     // A/B level match: extra attenuation, never gain.
    bool operator==(const MonitorOptions&) const = default;
};
// Delta = processed minus original, at the protected playback level. Stereo
// only: the dry copy uses virtual channels and the filters touch L and R.
inline std::string delta_profile(const AdvancedProfile& profile,unsigned rate,unsigned channels,std::string_view guid,ApoStage stage=ApoStage::post_mix,double trim=0){
    if(!std::isfinite(trim)||trim<0||!endpoint_guid(guid)||channels!=2||
       (profile.domain&&profile.domain!=LJEQ_EQ_LR&&profile.domain!=LJEQ_EQ_MS))return {};
    AdvancedProfile level=profile;
    // The preamp is a volume control, not a change of sound. Take the common
    // level out of the chain and apply it to the difference.
    const double common=profile.domain?std::max(profile.first.preamp_db,profile.second.preamp_db):profile.first.preamp_db;
    level.first.preamp_db-=common;
    if(profile.domain)level.second.preamp_db-=common;
    // A side below the common level keeps its own offset inside the chain.
    const auto text=system_profile(level,rate,channels,guid,stage,0);
    const auto marker=std::string("Channel: all\r\n");
    if(text.empty())return {};
    const auto start=text.find("Stage: ");
    if(start==text.npos)return {};
    const auto body_at=text.find("\r\n",start)+2;
    std::string body=text.substr(body_at);
    // The managed chain must stay on the two real channels.
    for(std::size_t at=body.find(marker);at!=body.npos;at=body.find(marker,at))
        body.replace(at,marker.size(),"Channel: L R\r\n");
    std::ostringstream out;out.imbue(std::locale::classic());
    out<<std::fixed<<std::setprecision(12)<<text.substr(0,body_at)
       <<"If: inputChannelCount == 2 and outputChannelCount == 2\r\nChannel: all\r\n"
       <<"Copy: LJDL=L LJDR=R\r\nChannel: L R\r\nEndIf:\r\n"<<body
       <<"If: inputChannelCount == 2 and outputChannelCount == 2\r\nChannel: all\r\n"
       <<"Copy: L=L+-1.0*LJDL R=R+-1.0*LJDR\r\n";
    const double gain=common-trim;
    if(gain!=0)out<<"Channel: L R\r\nPreamp: "<<gain<<" dB\r\nChannel: all\r\n";
    out<<"EndIf:\r\n";
    return out.str();
}
// The text published for the current listening options.
inline std::string monitored_profile(const AdvancedProfile& profile,unsigned rate,unsigned channels,std::string_view guid,ApoStage stage,double trim,const MonitorOptions& options){
    if(!std::isfinite(options.match_db)||options.match_db<0||options.match_db>48)return {};
    const double total=trim+options.match_db;
    return options.delta?delta_profile(profile,rate,channels,guid,stage,total):
        system_profile(profile,rate,channels,guid,stage,total);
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
