#pragma once
#include <ljeq/stereo_wire.hpp>
#include <ljeq/control_reply.hpp>
#include <algorithm>
#include <string_view>
namespace ljeq::wire {
// Endpoint-bound request framing for an already authenticated, single-producer
// connection. CRC is accidental corruption detection, NOT authentication.
// Use the complete canonical IMMDevice ID, not its friendly name or default role.
constexpr uint32_t endpoint_magic=0x45514a4c,endpoint_version=1;
constexpr std::size_t endpoint_limit=512,endpoint_header=20;
constexpr std::size_t endpoint_bytes=endpoint_header+endpoint_limit*2+stereo_max_bytes+checksum;
using EndpointBytes=std::array<uint8_t,endpoint_bytes>;
inline bool valid_endpoint(std::u16string_view id) noexcept {
    return !id.empty()&&id.size()<=endpoint_limit&&std::none_of(id.begin(),id.end(),[](char16_t c){return c<32||c==127;});
}
inline std::size_t encode_endpoint(std::u16string_view id,std::span<const uint8_t> payload,std::span<uint8_t> out) noexcept {
    StereoMessage m{};if(!valid_endpoint(id)||!decode_stereo(payload,m))return 0;
    const auto n=endpoint_header+2*id.size()+payload.size()+checksum;
    if(out.size()<n)return 0;
    std::size_t p=0;auto u32=[&](uint32_t v){put(out,p,v,4);};
    u32(endpoint_magic);u32(endpoint_version);u32(static_cast<uint32_t>(n));u32(static_cast<uint32_t>(id.size()));u32(static_cast<uint32_t>(payload.size()));
    for(auto c:id)put(out,p,c,2);
    for(auto b:payload)out[p++]=b;
    u32(crc(out.first(p)));return p;
}
inline bool decode_endpoint(std::span<const uint8_t> in,std::u16string_view expected,std::span<const uint8_t>& payload) noexcept {
    if(!valid_endpoint(expected)||in.size()<endpoint_header+checksum||in.size()>endpoint_bytes)return false;
    std::size_t p=0;auto u32=[&](){return static_cast<uint32_t>(get(in,p,4));};
    if(u32()!=endpoint_magic||u32()!=endpoint_version||u32()!=in.size())return false;
    const auto chars=u32(),n=u32();
    if(chars!=expected.size()||n>stereo_max_bytes||in.size()!=endpoint_header+2*std::size_t(chars)+n+checksum)return false;
    for(auto c:expected)if(get(in,p,2)!=c)return false;
    const auto data=in.subspan(p,n);p+=n;const auto sum=crc(in.first(p));if(u32()!=sum)return false;
    StereoMessage m{};if(!decode_stereo(data,m))return false;
    payload=data;return true;
}
// Status snapshots deliberately keep accepted and actually processed revisions
// distinct. Processed is read from the DSP, never inferred from a queue receipt.
constexpr uint32_t progress_magic=0x50514a4c;
constexpr std::size_t progress_bytes=36;
using ProgressBytes=std::array<uint8_t,progress_bytes>;
struct Progress {uint64_t accepted=0,processed=0;int32_t status=LJEQ_INVALID;};
inline bool encode_progress(Progress v,ProgressBytes& out)noexcept {
    if(v.processed>v.accepted||!reply_status(v.status))return false;
    std::size_t p=0;auto u32=[&](uint32_t x){put(out,p,x,4);};
    u32(progress_magic);u32(endpoint_version);u32(progress_bytes);put(out,p,v.accepted,8);put(out,p,v.processed,8);u32(std::bit_cast<uint32_t>(v.status));u32(crc(std::span(out).first(p)));return true;
}
inline bool decode_progress(std::span<const uint8_t> in,Progress& out)noexcept {
    if(in.size()!=progress_bytes)return false;
    std::size_t p=0;auto u32=[&](){return static_cast<uint32_t>(get(in,p,4));};
    if(u32()!=progress_magic||u32()!=endpoint_version||u32()!=progress_bytes)return false;
    Progress next{get(in,p,8),get(in,p,8),std::bit_cast<int32_t>(u32())};
    const auto sum=crc(in.first(p));if(u32()!=sum||next.processed>next.accepted||!reply_status(next.status))return false;
    out=next;return true;
}
// One session per authenticated endpoint/engine generation. Transport owns
// identity validation, lifetime and authorization; never called from APOProcess.
class EndpointControl {
    StereoSession session;
    StereoBytes last{};
    std::size_t last_size=0;
public:
    template<class Submit> bool request(std::span<const uint8_t> packet,std::u16string_view endpoint,Submit&& submit,ReplyBytes& reply){
        std::span<const uint8_t> payload;
        if(!decode_endpoint(packet,endpoint,payload))return false;
        StereoMessage m{};if(!decode_stereo(payload,m))return false;
        if(m.sequence==session.accepted_sequence()){
            const bool same=payload.size()==last_size&&std::equal(payload.begin(),payload.end(),last.begin());
            return encode_reply({m.sequence,same?LJEQ_OK:LJEQ_INVALID},reply);
        }
        const auto rc=session.accept(payload,submit);
        if(rc==LJEQ_OK){std::copy(payload.begin(),payload.end(),last.begin());last_size=payload.size();}
        return encode_reply({m.sequence,rc},reply);
    }
    bool progress(uint64_t processed,ProgressBytes& out)const noexcept {
        return encode_progress({session.accepted_sequence(),processed,LJEQ_OK},out);
    }
};
}
