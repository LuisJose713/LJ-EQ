#pragma once
#include <ljeq/control_wire.hpp>
#include <algorithm>
namespace ljeq::wire {
// Reply to a settings submission. A successful reply means queued, not yet audible.
constexpr uint32_t reply_magic=0x52454a4c;
constexpr std::size_t reply_bytes=32;
using ReplyBytes=std::array<uint8_t,reply_bytes>;
struct Reply {uint64_t sequence=0;int32_t status=LJEQ_INVALID;};
inline bool reply_status(int32_t s) noexcept {return s==LJEQ_OK||s==LJEQ_BUSY||s==LJEQ_INVALID||s==LJEQ_NO_MEMORY;}
inline bool encode_reply(Reply r,ReplyBytes& out) noexcept {
    if(!r.sequence||!reply_status(r.status))return false;
    std::size_t p=0;auto u32=[&](uint32_t v){put(out,p,v,4);};
    u32(reply_magic);u32(version);u32(reply_bytes);u32(0);put(out,p,r.sequence,8);u32(std::bit_cast<uint32_t>(r.status));u32(crc(std::span(out).first(p)));return true;
}
inline bool decode_reply(std::span<const uint8_t> in,uint64_t expected,Reply& out) noexcept {
    if(in.size()!=reply_bytes||!expected)return false;
    std::size_t p=0;auto u32=[&](){return static_cast<uint32_t>(get(in,p,4));};
    if(u32()!=reply_magic||u32()!=version||u32()!=reply_bytes||u32()!=0)return false;
    Reply r{get(in,p,8),std::bit_cast<int32_t>(u32())};
    const auto sum=crc(in.first(p));if(u32()!=sum||r.sequence!=expected||!reply_status(r.status))return false;
    out=r;return true;
}
// Transport must establish peer authorization before constructing this session.
// One request at a time; malformed messages receive no response and close transport.
class AuthorizedControl {
    Session session;
    Bytes last_packet{};
    std::size_t last_size=0;
public:
    template<class Submit> bool request(std::span<const uint8_t> bytes,Submit&& submit,ReplyBytes& out){
        Message m{};if(!decode(bytes,m))return false;
        // A transport may lose an acknowledgement. Within the SAME authorized
        // session, acknowledge only an exact repeat of the last accepted packet,
        // without queuing or processing it twice. Older or modified replays fail.
        if(m.sequence==session.accepted_sequence()){
            const bool identical=bytes.size()==last_size&&std::equal(bytes.begin(),bytes.end(),last_packet.begin());
            return encode_reply({m.sequence,identical?LJEQ_OK:LJEQ_INVALID},out);
        }
        const auto rc=session.accept(bytes,submit);
        if(rc==LJEQ_OK){std::copy(bytes.begin(),bytes.end(),last_packet.begin());last_size=bytes.size();}
        return encode_reply({m.sequence,rc},out);
    }
};
}
