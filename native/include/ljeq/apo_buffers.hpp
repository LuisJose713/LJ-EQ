#pragma once
#include <ljeq/effect_host.hpp>
#include <cstdint>

namespace ljeq {
// Both Windows property versions start with the same fields. The host owns
// the rest of the object, including the optional QPC timestamp. The signatures
// and flags come from the SDK in the adapter and from fixtures in offline tests.
template<class Flags>
struct ApoBufferTags {
    std::uint32_t v1,v2;
    Flags valid,silent,invalid;
};

template<class Property,class Flags>
inline void process_apo_buffers(EffectHost& host,unsigned ni,Property* const* in,
                                unsigned no,Property* const* out,ApoBufferTags<Flags> tags) noexcept {
    const auto recognized=[&](const Property* p) noexcept {
        return p&&(p->u32Signature==tags.v1||p->u32Signature==tags.v2);
    };
    if(no!=1||!out||!recognized(out[0]))return;
    auto* dst=out[0];
    // Input and output can describe the same connection. Snapshot before
    // changing either the frame count or the validity flags.
    HostPacket source{nullptr,0,BufferState::invalid};
    if(ni==1&&in&&recognized(in[0])){
        const auto* src=in[0];
        const auto state=src->u32BufferFlags==tags.valid?BufferState::valid:
            src->u32BufferFlags==tags.silent?BufferState::silent:BufferState::invalid;
        source={reinterpret_cast<float*>(src->pBuffer),src->u32ValidFrameCount,state};
    }
    HostPacket destination{reinterpret_cast<float*>(dst->pBuffer),0,BufferState::invalid};
    if((source.state==BufferState::valid&&reinterpret_cast<std::uintptr_t>(source.data)%alignof(float))||
       reinterpret_cast<std::uintptr_t>(destination.data)%alignof(float))source.state=BufferState::invalid;
    host.process(source,destination);
    dst->u32ValidFrameCount=destination.frames;
    dst->u32BufferFlags=destination.state==BufferState::valid?tags.valid:
        destination.state==BufferState::silent?tags.silent:tags.invalid;
}
}
