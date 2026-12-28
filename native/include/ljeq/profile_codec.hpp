#pragma once
#include <ljeq/editor_model.hpp>
#include <ljeq/control_wire.hpp>
#include <charconv>
#include <string>
#include <string_view>
#include <limits>
#include <locale>
#include <sstream>
#include <iomanip>
#include <type_traits>
namespace ljeq {
struct ProfileCodec {
    static constexpr std::size_t max_bytes=4096;
    static constexpr std::array<std::string_view,8> kinds{"LOW","BELL","HIGH","HPF","LPF","NOTCH","HPF24","LPF24"};
    static constexpr std::array<std::string_view,5> modes{"STEREO","MONO","LEFT","RIGHT","SWAP"};
    static bool split(std::string_view text,char delim,std::span<std::string_view> fields,unsigned& count){
        count=0;for(;;){if(count==fields.size())return false;auto pos=text.find(delim);fields[count++]=text.substr(0,pos);if(pos==text.npos)return true;text.remove_prefix(pos+1);}
    }
    template<class T> static bool number(std::string_view s,T& v){
        if(s.empty()||s.front()=='+')return false;
        if constexpr(std::is_floating_point_v<T>){
            // Floating from_chars/to_chars are unavailable on some Apple libc++ SDKs.
            // Classic locale, full consumption, no whitespace and finite values.
            std::istringstream in{std::string(s)};
            in.imbue(std::locale::classic());
            T parsed{};
            if(!(in>>std::noskipws>>parsed)||!in.eof()||!std::isfinite(parsed))return false;
            v=parsed;return true;
        }else{
            const auto r=std::from_chars(s.data(),s.data()+s.size(),v);
            return r.ec==std::errc{}&&r.ptr==s.data()+s.size();
        }
    }
    static bool boolean(std::string_view s,uint32_t& v){if(s=="true"){v=1;return true;}if(s=="false"){v=0;return true;}return false;}
    // Older v4 readers accept a 32-letter preset label and trust the actual
    // filters. Use that field to detect accidental edits and whole-row loss
    // without changing the record layout. This is not authentication.
    static constexpr std::string_view crc_prefix="CUSTOM_CRC_";
    static std::string crc_label(std::string_view plain){
        auto sum=wire::crc({reinterpret_cast<const uint8_t*>(plain.data()),plain.size()});
        std::string label(crc_prefix);
        // A..P encode hex digits in the legacy uppercase-only alphabet.
        for(int shift=28;shift>=0;shift-=4)label+=static_cast<char>('A'+((sum>>shift)&15u));
        return label;
    }
    static bool decode(std::string_view raw,unsigned rate,ljeq_settings_v1& out,unsigned& selected){
        if(raw.empty()||raw.size()>max_bytes)return false;
        std::array<std::string_view,LJEQ_MAX_BANDS+1> rows{};unsigned n=0;if(!split(raw,';',rows,n)||n<6)return false;
        std::array<std::string_view,8> head{};unsigned h=0;if(!split(rows[0],',',head,h))return false;
        if(!((h==4&&head[0]=="1")||(h==5&&head[0]=="2")||(h==6&&head[0]=="3")||(h==8&&head[0]=="4")))return false;
        ljeq_settings_v1 s{};if(ljeq_defaults(&s,sizeof(s))!=LJEQ_OK)return false;s.count=n-1;
        unsigned sel=0;if(!number(head[1],sel)||sel>=s.count||!boolean(head[2],s.bypass))return false;
        // Preset metadata is advisory; authoritative band values are always imported.
        if(head[3].empty()||head[3].size()>32||head[3].find_first_not_of("ABCDEFGHIJKLMNOPQRSTUVWXYZ_")!=head[3].npos)return false;
        if(h==8&&head[3].starts_with(crc_prefix)){
            std::string plain(raw);
            plain.replace(head[3].data()-raw.data(),head[3].size(),"CUSTOM");
            if(head[3]!=crc_label(plain))return false;
        }
        if(h>=5&&!number(head[4],s.preamp_db))return false;
        if(h>=6){auto it=std::find(modes.begin(),modes.end(),head[5]);if(it==modes.end())return false;s.mode=static_cast<uint32_t>(it-modes.begin());}
        if(h==8&&(!number(head[6],s.balance)||!number(head[7],s.width)))return false;
        for(unsigned i=0;i<s.count;++i){std::array<std::string_view,6> a{};unsigned k=0;if(!split(rows[i+1],',',a,k)||k!=6)return false;
            auto& b=s.bands[i];const auto it=std::find(kinds.begin(),kinds.end(),a[0]);if(it==kinds.end())return false;b.kind=static_cast<uint32_t>(it-kinds.begin());
            if(!boolean(a[1],b.enabled)||!number(a[2],b.hz)||!number(a[3],b.gain_db)||!number(a[4],b.q)||!number(a[5],b.slope))return false;
        }
        EditorModel validator;if(!validator.bind(rate,s))return false;out=s;selected=sel;return true;
    }
    static std::string encode(const ljeq_settings_v1& s,unsigned selected,unsigned rate,bool checked=false){
        EditorModel validator;if(selected>=s.count||!validator.bind(rate,s))return {};
        std::string raw="4,"+std::to_string(selected)+","+(s.bypass?"true":"false")+",CUSTOM,";
        const auto add=[&](double v){std::ostringstream out;out.imbue(std::locale::classic());out<<std::setprecision(std::numeric_limits<double>::max_digits10)<<v;raw+=out.str();};
        add(s.preamp_db);raw+=',';raw+=modes[s.mode];raw+=','+std::to_string(s.balance)+','+std::to_string(s.width);
        for(unsigned i=0;i<s.count;++i){const auto& b=s.bands[i];raw+=';';raw+=kinds[b.kind];raw+=b.enabled?",true,":",false,";add(b.hz);raw+=',';add(b.gain_db);raw+=',';add(b.q);raw+=',';add(b.slope);}
        if(checked)raw.replace(raw.find("CUSTOM"),6,crc_label(raw));
        return raw.size()<=max_bytes?raw:std::string{};
    }
};
}
