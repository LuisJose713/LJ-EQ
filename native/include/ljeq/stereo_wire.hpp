#pragma once
#include <ljeq/control_wire.hpp>
namespace ljeq::wire {
// v1 linked packets remain unchanged. A v2 envelope carries two complete v1
// snapshots with identical sequence numbers. CRC detects damage, not identity.
constexpr uint32_t stereo_version=2;
constexpr std::size_t stereo_header=32,stereo_max_bytes=stereo_header+2*max_bytes+checksum;
using StereoBytes=std::array<uint8_t,stereo_max_bytes>;
struct StereoMessage {uint64_t sequence=0;uint32_t domain=0;ljeq_settings_v1 first{},second{};};
inline bool neutral(const ljeq_settings_v1& s)noexcept{return s.mode==LJEQ_STEREO&&s.width==100&&s.balance==0;}
inline std::size_t encode_stereo(uint32_t domain,const ljeq_settings_v1& first,const ljeq_settings_v1& second,uint64_t sequence,std::span<uint8_t> out)noexcept{
    if(!domain)return encode(first,sequence,out);
    if((domain!=LJEQ_EQ_LR&&domain!=LJEQ_EQ_MS)||!neutral(first)||!neutral(second))return 0;
    Bytes a{},b{};const auto na=encode(first,sequence,a),nb=encode(second,sequence,b);
    if(!na||!nb)return 0;
    const auto total=stereo_header+na+nb+checksum;if(out.size()<total)return 0;
    std::size_t p=0;auto u32=[&](uint32_t v){put(out,p,v,4);};
    u32(magic);u32(stereo_version);u32(static_cast<uint32_t>(total));u32(domain);put(out,p,sequence,8);u32(static_cast<uint32_t>(na));u32(static_cast<uint32_t>(nb));
    for(std::size_t i=0;i<na;++i)out[p++]=a[i];for(std::size_t i=0;i<nb;++i)out[p++]=b[i];
    u32(crc(out.first(p)));return p;
}
inline bool decode_stereo(std::span<const uint8_t> in,StereoMessage& out)noexcept{
    if(in.size()<8||in.size()>stereo_max_bytes)return false;
    std::size_t p=0;auto u32=[&](){return static_cast<uint32_t>(get(in,p,4));};
    if(u32()!=magic)return false;const auto ver=u32();
    if(ver==version){Message m{};if(!decode(in,m))return false;out={m.sequence,0,m.settings,m.settings};return true;}
    if(ver!=stereo_version||in.size()<stereo_header+checksum)return false;
    if(u32()!=in.size())return false;
    const auto domain=u32();const auto seq=get(in,p,8);
    const auto na=u32(),nb=u32();
    if(!seq||(domain!=LJEQ_EQ_LR&&domain!=LJEQ_EQ_MS)||na>max_bytes||nb>max_bytes||in.size()!=stereo_header+std::size_t(na)+nb+checksum)return false;
    Message a{},b{};
    if(!decode(in.subspan(p,na),a)||!decode(in.subspan(p+na,nb),b)||a.sequence!=seq||b.sequence!=seq||!neutral(a.settings)||!neutral(b.settings))return false;
    p+=na+nb;const auto expected=crc(in.first(p));if(u32()!=expected)return false;
    out={seq,domain,a.settings,b.settings};return true;
}
// Single-producer session, one monotonic sequence across linked and split modes.
// Authorization is external; no partial submission of either domain.
class StereoSession {
    uint64_t last=0;
public:
    template<class Submit> int32_t accept(std::span<const uint8_t> bytes,Submit&& submit){
        StereoMessage m{};if(!decode_stereo(bytes,m)||m.sequence<=last)return LJEQ_INVALID;
        const auto rc=submit(m);if(rc==LJEQ_OK)last=m.sequence;return rc;
    }
    uint64_t accepted_sequence()const noexcept{return last;}
};
}
