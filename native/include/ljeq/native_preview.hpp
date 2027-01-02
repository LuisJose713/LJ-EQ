#pragma once
#include <ljeq/native_profile.hpp>

namespace ljeq::wire {
// Volatile commands are never valid persisted profiles. The full endpoint,
// confirmed revision, format and request age bind them to a single audition.
// No clock calls or packet decoding in the render callback.
// For listen actions the parameter word is attenuation in 0.01 dB units.
// Older receivers reject unknown actions without changing the saved curve.
enum class PreviewAction : uint32_t { cancel, tone, solo, delta, match };
struct PreviewRequest {
    uint64_t sequence=0,issued_ms=0;
    unsigned rate=0,channels=0;
    PreviewAction action=PreviewAction::cancel;
    unsigned slot=0;
    ljeq_settings_v1 curve{};
    bool valid_at(uint64_t now) const noexcept {
        if(!sequence||issued_ms>now||now-issued_ms>1500||rate<44100||rate>192000||
           (channels!=1&&channels!=2))return false;
        switch(action){
          case PreviewAction::cancel:return !slot;
          case PreviewAction::tone:return !slot&&!curve.bypass&&valid(curve);
          case PreviewAction::solo:return slot<LJEQ_MAX_BANDS;
          case PreviewAction::delta:return channels==2&&slot<=2400;
          case PreviewAction::match:return channels==2&&slot>0&&slot<=2400;
          default:return false;
        }
    }
};
constexpr uint32_t preview_magic=0x50564a4c;
constexpr std::size_t preview_header=44;
static_assert(preview_header+endpoint_limit*2+max_bytes+checksum<=native_max);
inline std::size_t encode_preview(std::u16string_view id,const PreviewRequest& req,NativeBytes& out) noexcept {
    if(!valid_endpoint(id)||!req.valid_at(req.issued_ms))return 0;
    std::size_t p=0;
    const auto word=[&](uint32_t value){put(out,p,value,4);};
    word(preview_magic);word(1);word(static_cast<uint32_t>(req.action));word(req.slot);
    word(req.rate);word(req.channels);put(out,p,req.sequence,8);put(out,p,req.issued_ms,8);
    word(static_cast<uint32_t>(id.size()));
    for(const auto ch:id)put(out,p,ch,2);
    if(req.action==PreviewAction::tone){
        const auto n=encode(req.curve,req.sequence,std::span(out).subspan(p));
        if(!n)return 0;
        p+=n;
    }
    word(crc(std::span(out).first(p)));return p;
}
inline bool decode_preview(std::span<const uint8_t> buf,std::u16string_view id,uint64_t now,PreviewRequest& out) noexcept {
    if(!valid_endpoint(id)||buf.size()<preview_header+2*id.size()+checksum||buf.size()>native_max)return false;
    std::size_t p=0;
    const auto word=[&]{return static_cast<uint32_t>(get(buf,p,4));};
    if(word()!=preview_magic||word()!=1)return false;
    PreviewRequest temp{};
    temp.action=static_cast<PreviewAction>(word());temp.slot=word();
    temp.rate=word();temp.channels=word();temp.sequence=get(buf,p,8);temp.issued_ms=get(buf,p,8);
    if(word()!=id.size())return false;
    for(const auto ch:id)if(get(buf,p,2)!=ch)return false;
    const auto end=buf.size()-checksum;
    if(temp.action==PreviewAction::tone){
        Message msg{};
        if(!decode(buf.subspan(p,end-p),msg)||msg.sequence!=temp.sequence)return false;
        temp.curve=msg.settings;p=end;
    }
    if(p!=end||word()!=crc(buf.first(end))||!temp.valid_at(now))return false;
    out=temp;return true;
}
}
