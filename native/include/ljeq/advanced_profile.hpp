#pragma once
#include <ljeq/profile_codec.hpp>
#include <ljeq/control_wire.hpp>
namespace ljeq {
// Separate versioned stereo document; linked EQ retains its exact v4 format.
// Never interpret a split document as a single-channel legacy profile.
struct AdvancedProfile {
    uint32_t domain=0; // 0 = linked, 1 = L/R, 2 = M/S
    ljeq_settings_v1 first{},second{};
    unsigned first_selected=0,second_selected=0,active=0;
};
struct AdvancedProfileCodec {
    static constexpr std::size_t max_bytes=2*ProfileCodec::max_bytes+128;
    static constexpr std::string_view magic="LJEQ-STEREO/1";
    static bool neutral(const ljeq_settings_v1& s) noexcept {
        return s.mode==LJEQ_STEREO&&s.balance==0&&s.width==100;
    }
    static uint32_t checksum(std::string_view text) noexcept {
        return wire::crc({reinterpret_cast<const uint8_t*>(text.data()),text.size()});
    }
    static std::string encode(const AdvancedProfile& p,unsigned rate){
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
        return body.size()<=max_bytes?body:std::string{};
    }
    static bool decode(std::string_view raw,unsigned rate,AdvancedProfile& out){
        if(raw.empty()||raw.size()>max_bytes)return false;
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
};
}
