#pragma once
#include <ljeq/hifi_multichannel.hpp>
#include <iomanip>
#include <locale>
#include <memory>
#include <sstream>
#include <string>
#include <string_view>
namespace ljeq::hifi {
// Portable settings only. Never treat saved slots as verified hardware.
// Caller must reconfirm the actual endpoint and map before starting playback.
inline constexpr std::size_t profile_limit=32768;
namespace profile_detail {
inline bool valid_eq(const ljeq::Settings& s,unsigned rate){
    ljeq::Prepared p{};
    return s.count==16&&s.stereo.mode==ljeq::Channels::stereo&&s.stereo.balance==0&&s.stereo.width==100&&ljeq::prepare(s,rate,p);
}
inline bool validate(const Config& c,unsigned rate){
    if(!valid_eq(c.master_eq,rate))return false;
    for(const auto& ch:c.channels){
        if(!valid_eq(ch.eq,rate)||!std::isfinite(ch.trim_db)||ch.trim_db< -24||ch.trim_db>6||
           !std::isfinite(ch.delay_ms)||ch.delay_ms<0||ch.delay_ms>30)return false;
    }
    auto engine=std::make_unique<Engine>();
    // In-memory validation only; does not open an audio device.
    return engine->configure(rate,c,true);
}
inline void write_eq(std::ostream& o,const ljeq::Settings& s){
    o<<s.preamp<<' '<<unsigned(s.bypass)<<'\n';
    for(const auto& b:s.bands)o<<unsigned(b.kind)<<' '<<b.hz<<' '<<b.gain<<' '<<b.q<<' '<<b.slope<<' '<<unsigned(b.enabled)<<'\n';
}
inline bool read_eq(std::istream& in,ljeq::Settings& s){
    s=flat_eq();unsigned bypass=0;
    if(!(in>>s.preamp>>bypass)||bypass>1)return false;
    s.bypass=bypass!=0;
    for(auto& b:s.bands){
        unsigned kind=0,enabled=0;
        if(!(in>>kind>>b.hz>>b.gain>>b.q>>b.slope>>enabled)||kind>2||enabled>1)return false;
        b.kind=static_cast<ljeq::Kind>(kind);b.enabled=enabled!=0;
    }
    return true;
}
}
inline bool encode_profile(const Config& c,unsigned rate,std::string& out){
    if(!profile_detail::validate(c,rate))return false;
    std::ostringstream o;o.imbue(std::locale::classic());o<<std::setprecision(17);
    o<<"LJEQ-HIFI 1\n"<<unsigned(c.mode)<<' '<<c.outputs<<' '<<c.cutoff<<' '<<c.ceiling_db<<' '<<c.rear_db<<' '<<c.crossover_slope<<' '<<unsigned(c.bass_feed)<<' '<<unsigned(c.custom_matrix)<<'\n';
    for(unsigned i=0;i<2;++i)o<<c.bass_phase_deg[i]<<' '<<c.subsonic_hz[i]<<'\n';
    o<<c.mixer.master_db<<' '<<unsigned(c.mixer.master_mute)<<' '<<c.mixer.mute_mask<<' '<<c.mixer.solo_mask<<'\n';
    for(double v:c.mixer.fader_db)o<<v<<' ';o<<'\n';
    profile_detail::write_eq(o,c.master_eq);
    for(unsigned i=0;i<6;++i){
        const auto& ch=c.channels[i];
        o<<ch.slot<<' '<<ch.trim_db<<' '<<ch.delay_ms<<' '<<unsigned(ch.invert)<<' '<<c.matrix[i][0]<<' '<<c.matrix[i][1]<<'\n';
        profile_detail::write_eq(o,ch.eq);
    }
    auto s=o.str();if(!o||s.size()>profile_limit)return false;
    out=std::move(s);return true;
}
inline bool decode_profile(std::string_view text,unsigned rate,Config& out){
    if(text.empty()||text.size()>profile_limit||text.find('\0')!=std::string_view::npos)return false;
    std::istringstream in{std::string(text)};in.imbue(std::locale::classic());
    std::string magic;unsigned version=0,mode=0,feed=0,custom=0,muted=0;
    Config c{};
    if(!(in>>magic>>version)||magic!="LJEQ-HIFI"||version!=1)return false;
    if(!(in>>mode>>c.outputs>>c.cutoff>>c.ceiling_db>>c.rear_db>>c.crossover_slope>>feed>>custom)||mode>=6||feed>1||custom>1)return false;
    c.mode=static_cast<Mode>(mode);c.bass_feed=static_cast<BassFeed>(feed);c.custom_matrix=custom!=0;
    for(unsigned i=0;i<2;++i)if(!(in>>c.bass_phase_deg[i]>>c.subsonic_hz[i]))return false;
    if(!(in>>c.mixer.master_db>>muted>>c.mixer.mute_mask>>c.mixer.solo_mask)||muted>1)return false;
    c.mixer.master_mute=muted!=0;
    for(double& v:c.mixer.fader_db)if(!(in>>v))return false;
    if(!profile_detail::read_eq(in,c.master_eq))return false;
    for(unsigned i=0;i<6;++i){
        auto& ch=c.channels[i];unsigned invert=0;
        if(!(in>>ch.slot>>ch.trim_db>>ch.delay_ms>>invert>>c.matrix[i][0]>>c.matrix[i][1])||invert>1)return false;
        ch.invert=invert!=0;
        if(!profile_detail::read_eq(in,ch.eq))return false;
    }
    in>>std::ws;if(!in.eof()||!profile_detail::validate(c,rate))return false;
    out=c;return true;
}
}
