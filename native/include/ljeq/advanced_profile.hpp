#pragma once
#include <ljeq/profile_codec.hpp>
#include <ljeq/control_wire.hpp>
#include <ljeq/dynamic_eq.hpp>
namespace ljeq {
// Separate versioned stereo document; linked EQ retains its exact v4 format.
// Never interpret a split document as a single-channel legacy profile.
using DynamicBands=std::array<ljeq_dynamic_band_v1,LJEQ_DYNAMIC_SLOTS>;
inline ljeq_dynamic_band_v1 default_dynamic_band(double hz=1000,double q=1) noexcept {
    return {sizeof(ljeq_dynamic_band_v1),0,hz,q,-30,-6,10,100};
}
inline bool same_dynamic_band(const ljeq_dynamic_band_v1& a,const ljeq_dynamic_band_v1& b) noexcept {
    return a.struct_size==b.struct_size&&a.enabled==b.enabled&&a.hz==b.hz&&a.q==b.q&&a.threshold_db==b.threshold_db&&a.range_db==b.range_db&&a.attack_ms==b.attack_ms&&a.release_ms==b.release_ms;
}
struct AdvancedProfile {
    uint32_t domain=0; // 0 = linked, 1 = L/R, 2 = M/S
    ljeq_settings_v1 first{},second{};
    unsigned first_selected=0,second_selected=0,active=0;
    DynamicBands dynamic{};
    std::array<uint32_t,2> locks{}; // Canonical L/R or M/S order, independent of the active tab.
    bool has_locks()const noexcept {return locks[0]||locks[1];}
    bool has_dynamic()const noexcept {for(const auto& b:dynamic)if(b.struct_size)return true;return false;}
    bool dynamic_enabled()const noexcept {for(const auto& b:dynamic)if(b.struct_size&&b.enabled&&b.range_db<0)return true;return false;}
};
struct AdvancedProfileCodec {
    static constexpr std::size_t static_max_bytes=2*ProfileCodec::max_bytes+128,max_bytes=static_max_bytes+4096;
    static constexpr std::string_view magic="LJEQ-STEREO/1";
    static bool neutral(const ljeq_settings_v1& s) noexcept {
        return s.mode==LJEQ_STEREO&&s.balance==0&&s.width==100;
    }
    static uint32_t checksum(std::string_view text) noexcept {
        return wire::crc({reinterpret_cast<const uint8_t*>(text.data()),text.size()});
    }
    static std::string encode_static(const AdvancedProfile& p,unsigned rate){
        auto first=ProfileCodec::encode(p.first,p.first_selected,rate);
        if(first.empty())return {};
        if(p.domain==0)return p.active==0?first:std::string{};
        if((p.domain!=LJEQ_EQ_LR&&p.domain!=LJEQ_EQ_MS)||p.active>1||!neutral(p.first)||!neutral(p.second))return {};
        const auto second=ProfileCodec::encode(p.second,p.second_selected,rate);
        if(second.empty())return {};
        std::string body(magic);body+='\n';body+=p.domain==LJEQ_EQ_LR?"LR":"MS";
        body+='\n';body+=std::to_string(p.active);body+='\n';body+=first;body+='\n';body+=second;body+='\n';
        const auto crc=checksum(body);
        body+=std::to_string(crc);
        return body.size()<=static_max_bytes?body:std::string{};
    }
    static bool decode_static(std::string_view raw,unsigned rate,AdvancedProfile& out){
        if(raw.empty()||raw.size()>static_max_bytes)return false;
        AdvancedProfile p{};
        if(!raw.starts_with("LJEQ-STEREO/")){
            if(!ProfileCodec::decode(raw,rate,p.first,p.first_selected))return false;
            p.second=p.first;p.second_selected=p.first_selected;
            out=p;return true;
        }
        std::array<std::string_view,6> rows{};unsigned count=0;
        if(!ProfileCodec::split(raw,'\n',rows,count)||count!=rows.size()||rows[0]!=magic)return false;
        if(rows[1]=="LR")p.domain=LJEQ_EQ_LR;else if(rows[1]=="MS")p.domain=LJEQ_EQ_MS;else return false;
        uint32_t expected=0;
        if(!ProfileCodec::number(rows[5],expected)||expected!=checksum(raw.substr(0,raw.size()-rows[5].size())))return false;
        if(!ProfileCodec::number(rows[2],p.active)||p.active>1)return false;
        if(!ProfileCodec::decode(rows[3],rate,p.first,p.first_selected)||!ProfileCodec::decode(rows[4],rate,p.second,p.second_selected)||!neutral(p.first)||!neutral(p.second))return false;
        out=p;return true;
    }
    static std::string encode_payload(const AdvancedProfile& p,unsigned rate){
        const auto base=encode_static(p,rate);if(base.empty())return {};
        if(!p.has_dynamic())return base;
        std::string body="LJEQ-DYNAMIC/1|"+base+"|";
        std::ostringstream fields;fields.imbue(std::locale::classic());fields<<std::setprecision(std::numeric_limits<double>::max_digits10);
        bool first=true;
        for(unsigned i=0;i<p.dynamic.size();++i){
            const auto& b=p.dynamic[i];if(!b.struct_size)continue;
            DynamicEq::PreparedBand prepared{};if(!DynamicEq::prepare(rate,i,b,prepared))return {};
            if(!first)fields<<';';first=false;
            fields<<i<<','<<b.enabled<<','<<b.hz<<','<<b.q<<','<<b.threshold_db<<','<<b.range_db<<','<<b.attack_ms<<','<<b.release_ms;
        }
        body+=fields.str();body+='|';body+=std::to_string(checksum(body));
        return body.size()<=max_bytes?body:std::string{};
    }
    static bool valid_locks(const AdvancedProfile& p) noexcept {
        static_assert(LJEQ_MAX_BANDS<32);
        return !(p.locks[0]>>p.first.count)&&!(p.locks[1]>>(p.domain?p.second.count:0));
    }
    static std::string encode(const AdvancedProfile& p,unsigned rate){
        auto base=encode_payload(p,rate);
        if(base.empty()||!p.has_locks())return base;
        if(!valid_locks(p))return {};
        auto body="LJEQ-LOCK/1|"+std::to_string(p.locks[0])+"|"+std::to_string(p.locks[1])+"|"+base+"|";
        body+=std::to_string(checksum(body));
        return body.size()<=max_bytes?body:std::string{};
    }
    // Split and dynamic documents already carry a checksum of the whole file.
    // Keep ordinary interchange encoding and existing backup bytes unchanged.
    static std::string encode_for_storage(const AdvancedProfile& p,unsigned rate){
        if(p.domain||p.has_dynamic()||p.has_locks())return encode(p,rate);
        return p.active?std::string{}:ProfileCodec::encode(p.first,p.first_selected,rate,true);
    }
    static bool decode_payload(std::string_view raw,unsigned rate,AdvancedProfile& out){
        if(raw.empty()||raw.size()>max_bytes)return false;
        if(!raw.starts_with("LJEQ-DYNAMIC/"))return decode_static(raw,rate,out);
        std::array<std::string_view,4> sections{};unsigned n=0;
        if(!ProfileCodec::split(raw,'|',sections,n)||n!=4||sections[0]!="LJEQ-DYNAMIC/1")return false;
        uint32_t crc=0;if(!ProfileCodec::number(sections[3],crc)||crc!=checksum(raw.substr(0,raw.size()-sections[3].size())))return false;
        AdvancedProfile p{};if(!decode_static(sections[1],rate,p))return false;
        std::array<std::string_view,LJEQ_DYNAMIC_SLOTS> rows{};unsigned count=0;
        if(sections[2].empty()||!ProfileCodec::split(sections[2],';',rows,count))return false;
        for(unsigned i=0;i<count;++i){
            std::array<std::string_view,8> v{};unsigned size=0,slot=0;
            if(!ProfileCodec::split(rows[i],',',v,size)||size!=8||!ProfileCodec::number(v[0],slot)||slot>=p.dynamic.size()||p.dynamic[slot].struct_size)return false;
            auto b=default_dynamic_band();
            if(!ProfileCodec::number(v[1],b.enabled)||!ProfileCodec::number(v[2],b.hz)||!ProfileCodec::number(v[3],b.q)||!ProfileCodec::number(v[4],b.threshold_db)||!ProfileCodec::number(v[5],b.range_db)||!ProfileCodec::number(v[6],b.attack_ms)||!ProfileCodec::number(v[7],b.release_ms))return false;
            DynamicEq::PreparedBand prepared{};if(!DynamicEq::prepare(rate,slot,b,prepared))return false;
            p.dynamic[slot]=b;
        }
        out=p;return true;
    }
    static bool decode(std::string_view raw,unsigned rate,AdvancedProfile& out){
        if(!raw.starts_with("LJEQ-LOCK/"))return decode_payload(raw,rate,out);
        constexpr std::string_view magic_lock="LJEQ-LOCK/1|";
        if(raw.size()>max_bytes||!raw.starts_with(magic_lock))return false;
        const auto end=raw.rfind('|');
        uint32_t crc=0;
        if(end<magic_lock.size()||!ProfileCodec::number(raw.substr(end+1),crc)||
           crc!=checksum(raw.substr(0,end+1)))return false;
        raw=raw.substr(magic_lock.size(),end-magic_lock.size());
        std::array<uint32_t,2> masks{};
        for(auto& mask:masks){
            const auto split=raw.find('|');
            if(split==raw.npos||!ProfileCodec::number(raw.substr(0,split),mask))return false;
            raw.remove_prefix(split+1);
        }
        AdvancedProfile p{};
        if(!decode_payload(raw,rate,p))return false;
        p.locks=masks;
        if(!p.has_locks()||!valid_locks(p))return false;
        out=p;return true;
    }
};
}
