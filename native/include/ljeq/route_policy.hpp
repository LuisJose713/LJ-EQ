#pragma once
#include <ljeq/wave_format.hpp>
#include <string>
#include <optional>
namespace ljeq {
enum class Flow { capture, render };
struct Endpoint {
    std::wstring id, name;
    Flow flow;
    std::optional<WaveFormat> mix;
    bool active;
};
// Reopening the default endpoint with the same ID can yield a different
// shared mix. Never keep decoding against stale PCM geometry or device data.
inline bool same_render_binding(const Endpoint& bound,const Endpoint& current) noexcept {
    return bound.active&&current.active&&bound.flow==Flow::render&&current.flow==Flow::render&&
        !bound.id.empty()&&bound.id==current.id&&!bound.name.empty()&&bound.name==current.name&&
        bound.mix&&current.mix&&*bound.mix==*current.mix;
}
enum class RouteError { ok, missing_id, inactive, wrong_direction, same_endpoint, unconfirmed, unsupported_format, rate_mismatch, channel_mismatch };
// User must explicitly confirm the virtual source and physical destination.
// Names and default-device aliases are not trusted as proof of topology.
inline RouteError validate_route(const Endpoint& in,const Endpoint& out,bool virtual_source_confirmed,bool physical_output_confirmed) noexcept {
    if(in.id.empty()||out.id.empty())return RouteError::missing_id;
    if(!in.active||!out.active)return RouteError::inactive;
    if(in.flow!=Flow::capture||out.flow!=Flow::render)return RouteError::wrong_direction;
    if(in.id==out.id)return RouteError::same_endpoint;
    if(!virtual_source_confirmed||!physical_output_confirmed)return RouteError::unconfirmed;
    if(!in.mix||!out.mix)return RouteError::unsupported_format;
    if(in.mix->rate!=out.mix->rate)return RouteError::rate_mismatch;
    if(in.mix->channels!=out.mix->channels)return RouteError::channel_mismatch;
    // Reuse the converter validation with zero frames; no buffers are accessed.
    if(!decode_wave_pcm(*in.mix,{}, {},0)||!decode_wave_pcm(*out.mix,{}, {},0))return RouteError::unsupported_format;
    return RouteError::ok;
}
}
