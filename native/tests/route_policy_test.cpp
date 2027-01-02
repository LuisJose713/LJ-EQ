#include <ljeq/route_policy.hpp>
#include <stdexcept>
#include <iostream>
using namespace ljeq;
void check(bool x){if(!x)throw std::runtime_error("route policy regression");}
int main(){
    std::wstring media=L"cable",console=L"cable",target=L"speakers";
    int writes=0;
    auto read=[&](bool secondary){return secondary?console:media;};
    auto set=[&](bool secondary){++writes;(secondary?console:media)=target;return true;};
    check(move_playback(L"cable",target,true,false,read,set)&&writes==2&&media==target&&console==target);
    check(!move_playback(L"cable",target,true,false,read,set)&&writes==2);
    media=L"cable";console=L"user choice";
    check(move_playback(L"cable",target,true,false,read,set)&&writes==3&&console==L"user choice");
    media=console=L"cable";
    check(!move_playback(L"cable",target,true,false,read,[](bool){return false;}));
    auto partial=[&](bool secondary){if(secondary)return false;media=target;return true;};
    check(!move_playback(L"cable",target,true,false,read,partial));
    console=media;target=L"cable";
    check(move_playback(L"speakers",target,true,true,read,partial)&&media==target);
    check(handoff_level(false,1.f,.7f)==.7f);
    check(handoff_level(false,.2f,.7f)==.2f);
    check(handoff_level(false,.2f,.2f)==.2f);
    check(handoff_level(true,1.f,1.f)==0.f);
    check(handoff_level(false,0.f,1.f)==0.f);
    check(!handoff_level(false,1.1f,.5f)&&!handoff_level(false,.5f,-1.f));
    const WaveFormat f{SampleType::ieee_float,48000,2,32,32,8};
    Endpoint in{L"capture-id",L"Cable",Flow::capture,f,true},out{L"render-id",L"Speakers",Flow::render,f,true};
    check(validate_route(in,out,true,true)==RouteError::ok);
    check(validate_route(in,out,false,true)==RouteError::unconfirmed);
    check(validate_route(in,out,true,false)==RouteError::unconfirmed);
    auto b=out;b.id=in.id;check(validate_route(in,b,true,true)==RouteError::same_endpoint);
    b=out;b.id.clear();check(validate_route(in,b,true,true)==RouteError::missing_id);
    b=out;b.active=false;check(validate_route(in,b,true,true)==RouteError::inactive);
    b=out;b.flow=Flow::capture;check(validate_route(in,b,true,true)==RouteError::wrong_direction);
    b=out;b.mix.reset();check(validate_route(in,b,true,true)==RouteError::unsupported_format);
    b=out;b.mix->rate=44100;check(validate_route(in,b,true,true)==RouteError::rate_mismatch);
    b=out;b.mix->channels=1;check(validate_route(in,b,true,true)==RouteError::channel_mismatch);
    b=out;b.name=in.name;check(validate_route(in,b,true,true)==RouteError::ok);
    b=out;b.mix=WaveFormat{SampleType::pcm_integer,48000,2,24,24,6};check(validate_route(in,b,true,true)==RouteError::ok);
    // A matching nominal rate and channel count do not prove a valid PCM layout.
    b=out;b.mix->frame_bytes=0;check(validate_route(in,b,true,true)==RouteError::unsupported_format);
    b=out;b.mix->valid_bits=24;check(validate_route(in,b,true,true)==RouteError::unsupported_format);
    b=out;b.mix->container_bits=64;check(validate_route(in,b,true,true)==RouteError::unsupported_format);
    b=out;b.mix->type=static_cast<SampleType>(99);check(validate_route(in,b,true,true)==RouteError::unsupported_format);
    auto a=in;a.mix->frame_bytes=0;check(validate_route(a,out,true,true)==RouteError::unsupported_format);
    a=in;b=out;a.mix->rate=b.mix->rate=8000;check(validate_route(a,b,true,true)==RouteError::unsupported_format);
    a=in;b=out;a.mix->channels=b.mix->channels=0;check(validate_route(a,b,true,true)==RouteError::unsupported_format);
    a=in;b=out;a.mix=WaveFormat{SampleType::pcm_integer,192000,1,32,24,4};b.mix=a.mix;check(validate_route(a,b,true,true)==RouteError::ok);
    check(same_render_binding(out,out));
    b=out;b.mix->rate=96000;check(!same_render_binding(out,b));
    b=out;b.mix->channels=6;check(!same_render_binding(out,b));
    b=out;b.mix->type=SampleType::pcm_integer;check(!same_render_binding(out,b));
    b=out;b.mix->valid_bits=24;check(!same_render_binding(out,b));
    b=out;b.mix->container_bits=24;check(!same_render_binding(out,b));
    b=out;b.mix->frame_bytes=6;check(!same_render_binding(out,b));
    b=out;b.name=L"CABLE Input";check(!same_render_binding(out,b));
    b=out;b.id=L"new";check(!same_render_binding(out,b));
    b=out;b.mix.reset();check(!same_render_binding(out,b)&&!same_render_binding(b,b));
    b=out;b.active=false;check(!same_render_binding(out,b));
    check(!same_render_binding(in,in)&&same_render_binding(out,out));
    const auto bt=playback_priority(L"BTHENUM\\DEVICE",L"buds",true,false);
    const auto usb=playback_priority(L"USB\\VID",L"altavoces (redmi headphones neo)",false,true);
    const auto phones=playback_priority(L"HDAUDIO\\FUNC",L"auriculares",true,false);
    const auto speakers=playback_priority(L"INTELAUDIO\\FUNC",L"altavoces",false,true);
    check(bt>usb&&usb==phones&&phones>speakers&&speakers>0);
    check(playback_priority(L"HDAUDIO\\FUNC",L"hdmi",false,false)<speakers);
    check(playback_priority(L"ROOT\\MEDIA",L"speakers",false,true)==0);
    check(playback_priority(L"USB\\VID",L"virtual cable",false,true)==0);
    check(playback_priority(L"",L"headphones",true,false)==0);
    check(playback_priority(L"BTHHFENUM\\DEV",L"headset",true,false)==bt);
    check(cable_gain(true,1,0)==0&&cable_gain(false,0,-96)==0);
    check(cable_gain(false,1,0)==1&&cable_gain(false,1,5)==1);
    check(std::abs(cable_gain(false,.5f,-6.0206f)-.5f)<.0001f);
    check(cable_gain(false,.3f,-12)<cable_gain(false,.9f,-2));
    check(cable_gain(false,NAN,0)==0&&cable_gain(false,.4f,NAN)==0);
    check(cable_compatible(in,out));
    b=out;b.mix->rate=44100;
    check(cable_compatible(in,b)&&validate_route(in,b,true,true)==RouteError::rate_mismatch);
    b.mix->rate=8000;check(!cable_compatible(in,b));
    b.mix->rate=44100;b.mix->channels=1;b.mix->frame_bytes=4;check(!cable_compatible(in,b));
    b=out;b.active=false;check(!cable_compatible(in,b));
    b=out;b.id=in.id;check(!cable_compatible(in,b));
    b=out;b.mix.reset();check(!cable_compatible(in,b));
    // A USB or Bluetooth device can report a nominal dB setting while
    // Windows still changes the master slider. Zero and mute are absolute.
    for(int step=0;step<=100;++step){
        const auto v=step/100.f;
        check(cable_gain(false,v,0.f)==v&&cable_gain(true,v,0.f)==0.f);
        check(cable_gain(false,v,-9.f)<=v);
    }
    OutputRecovery recovery;
    check(recovery.begin(0,false,false));
    check(!recovery.begin(1199,false,false)&&recovery.begin(1200,false,false));
    recovery.failed(L"BT",1300);
    check(recovery.begin(1300,false,true)&&recovery.unavailable==L"BT");
    check(recovery.begin(2500,true,true));
    check(!recovery.begin(17000,true,true));
    check(recovery.begin(17500,true,true)&&recovery.unavailable==L"BT");
    recovery.changed(false);
    check(recovery.begin(17501,true,true)&&recovery.unavailable==L"BT");
    recovery.changed(true);
    check(recovery.begin(17502,true,true)&&recovery.unavailable.empty());
    recovery.failed(L"USB",18000);
    check(recovery.begin(18001,false,false)&&recovery.unavailable==L"USB");
    check(recovery.begin(23000,false,false)&&recovery.unavailable.empty());
    check(!recovery.begin(23001,false,false));
    std::cout<<"OK: route validation and same-ID mix changes\n";
}
