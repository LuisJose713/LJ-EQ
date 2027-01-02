#pragma once
#include <ljeq/wave_format.hpp>
#include <string>
#include <optional>
#include <string_view>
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
// Require a verified pair or a manually selected route.
// Names and default-device aliases are not trusted as proof of topology.
inline RouteError validate_route(const Endpoint& in,const Endpoint& out,bool virtual_source_confirmed,bool physical_output_confirmed) noexcept {
    if(in.id.empty()||out.id.empty())return RouteError::missing_id;
    if(!in.active||!out.active)return RouteError::inactive;
    if(in.flow!=Flow::capture||out.flow!=Flow::render)return RouteError::wrong_direction;
    if(in.id==out.id)return RouteError::same_endpoint;
    if(!virtual_source_confirmed||!physical_output_confirmed)return RouteError::unconfirmed;
    if(!in.mix||!out.mix)return RouteError::unsupported_format;
    if(in.mix->rate!=out.mix->rate)return RouteError::rate_mismatch;
    if(surround51(*in.mix)&&out.mix->channels==2)
        return decode_wave_pcm(*in.mix,{}, {},0,true)&&decode_wave_pcm(*out.mix,{}, {},0)?
            RouteError::ok:RouteError::unsupported_format;
    if(in.mix->channels!=out.mix->channels)return RouteError::channel_mismatch;
    // Reuse the converter validation with zero frames; no buffers are accessed.
    if(!decode_wave_pcm(*in.mix,{}, {},0)||!decode_wave_pcm(*out.mix,{}, {},0))return RouteError::unsupported_format;
    return RouteError::ok;
}

// The bus is the PnP parent of an active render endpoint, never the
// user-editable display name. Speaker-labelled USB headphones are common.
inline int playback_priority(std::wstring_view bus,std::wstring_view label,bool headphones,bool speakers){
    if(label.find(L"virtual")!=label.npos||label.find(L"cable")!=label.npos||
       label.find(L"voicemeeter")!=label.npos||label.find(L"loopback")!=label.npos)return 0;
    if(bus.starts_with(L"BTH")||bus.starts_with(L"BLUETOOTH"))return 50;
    const bool usb=bus.starts_with(L"USB\\");
    if(!usb&&!bus.starts_with(L"HDAUDIO\\")&&!bus.starts_with(L"INTELAUDIO\\")&&
       !bus.starts_with(L"PCI\\")&&!bus.starts_with(L"ACPI\\")&&!bus.starts_with(L"SWC\\")&&
       !bus.starts_with(L"AMDACP\\"))return 0;
    for(auto word:{L"headphone",L"earbud",L"headset",L"audífono",L"audifono",L"auricular"})
        if(label.find(word)!=label.npos)headphones=true;
    return headphones?40:usb?30:speakers?20:10;
}
inline float cable_gain(bool muted,float scalar,float decibels) noexcept {
    if(muted||!std::isfinite(scalar)||scalar<=0||scalar>1||!std::isfinite(decibels))return 0.f;
    // A driver may report a fixed 0 dB even as its scalar changes.
    return std::min(scalar,std::pow(10.f,std::min(0.f,decibels)/20.f));
}
// The console may track multimedia automatically. Only move it explicitly
// while it is still on the original endpoint. On resume, never stop a
// working bridge just because the secondary role stayed on speakers.
template<class Read,class Set>
bool move_playback(const std::wstring& from,const std::wstring& to,bool console,bool resuming,Read read,Set set){
    if(from.empty()||to.empty()||from==to||read(false)!=from)return false;
    if(!set(false))return false;
    if(console&&read(true)==from)set(true);
    return read(false)==to&&(resuming||!console||read(true)!=from);
}
// Absolute ceiling on exit. Repeated transfers must never ratchet levels down.
inline std::optional<float> handoff_level(bool muted,float source,float target) noexcept {
    if(!std::isfinite(source)||!std::isfinite(target)||source<0||source>1||target<0||target>1)return {};
    return muted?0.f:std::min(source,target);
}
// Do not interrupt a working fallback to retry the same unavailable output.
// If there is no working stream, allow a bounded periodic retry instead.
struct OutputRecovery {
    std::wstring unavailable;
    std::uint64_t retry=0,next=0;
    void failed(const std::wstring& id,std::uint64_t now){
        unavailable=id;retry=now+5000;next=0;
    }
    void changed(bool arrived){
        next=0;
        if(arrived)unavailable.clear();
    }
    bool begin(std::uint64_t now,bool playing,bool watching){
        if(now<next)return false;
        if(!playing&&now>=retry)unavailable.clear();
        next=now+(playing&&watching?15000:1200);
        return true;
    }
};
// A shared-mode renderer can convert sample rates. The DSP and bridge
// run at source rate. Discrete 5.1 currently requires a matching stereo clock.
inline bool cable_compatible(const Endpoint& input,const Endpoint& output){
    const auto error=validate_route(input,output,true,true);
    if(error!=RouteError::rate_mismatch)return error==RouteError::ok;
    if(surround51(*input.mix)||!decode_wave_pcm(*output.mix,{}, {},0))return false;
    auto adjusted=output;
    adjusted.mix->rate=input.mix->rate;
    return validate_route(input,adjusted,true,true)==RouteError::ok;
}
}
