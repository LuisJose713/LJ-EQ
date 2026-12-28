#pragma once
#include <ljeq/api.h>
#include <array>
#include <bit>
#include <cmath>
#include <cstdint>
#include <limits>
#include <span>

namespace ljeq::wire {
// Local control protocol, not authentication. Transport must enforce peer identity/ACL.
// Explicit little-endian fields; no ABI padding or arbitrary memory copies.
static_assert(sizeof(double)==8 && std::numeric_limits<double>::is_iec559);
constexpr uint32_t magic=0x51454a4c,version=1;
constexpr std::size_t header=24, body=28, band_bytes=40, checksum=4;
constexpr std::size_t max_bytes=header+body+LJEQ_MAX_BANDS*band_bytes+checksum;
using Bytes=std::array<uint8_t,max_bytes>;
inline void put(std::span<uint8_t> b,std::size_t& p,uint64_t v,unsigned n) noexcept {for(unsigned i=0;i<n;++i)b[p++]=uint8_t(v>>(8*i));}
inline uint64_t get(std::span<const uint8_t> b,std::size_t& p,unsigned n) noexcept {uint64_t v=0;for(unsigned i=0;i<n;++i)v|=uint64_t(b[p++])<<(8*i);return v;}
inline uint32_t crc(std::span<const uint8_t> b) noexcept {uint32_t c=0xffffffffu;for(auto v:b){c^=v;for(int j=0;j<8;++j)c=(c>>1)^(0xedb88320u&uint32_t(0u-(c&1u)));}return ~c;}
inline bool range(double x,double lo,double hi) noexcept{return std::isfinite(x)&&x>=lo&&x<=hi;}
inline bool valid(const ljeq_settings_v1& s) noexcept {
    if(s.abi_version!=LJEQ_ABI_VERSION||s.struct_size!=sizeof(s)||s.reserved||s.count<5||s.count>LJEQ_MAX_BANDS||s.bypass>1||s.mode>LJEQ_SWAP||s.width>150||s.balance< -100||s.balance>100||!range(s.preamp_db,-24,0))return false;
    for(uint32_t i=0;i<s.count;++i){const auto& b=s.bands[i];if(b.kind>LJEQ_LAST_FILTER||b.enabled>1||!range(b.hz,20,20000)||!range(b.gain_db,-LJEQ_MAX_BAND_GAIN_DB,LJEQ_MAX_BAND_GAIN_DB)||!range(b.q,.25,10)||!range(b.slope,.1,1))return false;}
    return true;
}
inline std::size_t encode(const ljeq_settings_v1& s,uint64_t seq,std::span<uint8_t> out) noexcept {
    if(!seq||!valid(s))return 0;
    const auto n=header+body+s.count*band_bytes+checksum;if(out.size()<n)return 0;
    std::size_t p=0;auto u32=[&](uint32_t v){put(out,p,v,4);};auto f64=[&](double v){put(out,p,std::bit_cast<uint64_t>(v),8);};
    u32(magic);u32(version);u32(static_cast<uint32_t>(n));u32(0);put(out,p,seq,8);
    u32(s.count);u32(s.bypass);u32(s.mode);u32(s.width);u32(std::bit_cast<uint32_t>(s.balance));f64(s.preamp_db);
    for(uint32_t i=0;i<s.count;++i){const auto& b=s.bands[i];f64(b.hz);f64(b.gain_db);f64(b.q);f64(b.slope);u32(b.kind);u32(b.enabled);}
    u32(crc(out.first(p)));return p;
}
struct Message { uint64_t sequence=0;ljeq_settings_v1 settings{}; };
inline bool decode(std::span<const uint8_t> in,Message& out) noexcept {
    if(in.size()<header+body+5*band_bytes+checksum||in.size()>max_bytes)return false;
    std::size_t p=0;auto u32=[&](){return static_cast<uint32_t>(get(in,p,4));};auto f64=[&](){return std::bit_cast<double>(get(in,p,8));};
    if(u32()!=magic||u32()!=version||u32()!=in.size()||u32()!=0)return false;
    Message m{};m.sequence=get(in,p,8);if(!m.sequence)return false;
    auto& s=m.settings;s.abi_version=LJEQ_ABI_VERSION;s.struct_size=sizeof(s);s.count=u32();
    if(s.count<5||s.count>LJEQ_MAX_BANDS||in.size()!=header+body+s.count*band_bytes+checksum)return false;
    s.bypass=u32();s.mode=u32();s.width=u32();s.balance=std::bit_cast<int32_t>(u32());s.preamp_db=f64();
    for(uint32_t i=0;i<s.count;++i){auto& b=s.bands[i];b.hz=f64();b.gain_db=f64();b.q=f64();b.slope=f64();b.kind=u32();b.enabled=u32();}
    const auto expected=crc(in.first(p));if(u32()!=expected||!valid(s))return false;
    out=m;return true;
}
// One authenticated control session, one producer. Retry BUSY with the same
// sequence; update the sequence only after the engine accepted the snapshot.
class Session {
    uint64_t last=0;
public:
    template<class Submit> int32_t accept(std::span<const uint8_t> input,Submit&& submit){
        Message m{};if(!decode(input,m)||m.sequence<=last)return LJEQ_INVALID;
        const auto status=submit(m.settings);if(status==LJEQ_OK)last=m.sequence;return status;
    }
    uint64_t accepted_sequence() const noexcept{return last;}
};
}
