#include <algorithm>
#include <cmath>
#include <source_location>
#include <ljeq/stream_bridge.hpp>
#include <memory>
#include <vector>
#include <iostream>
#include <stdexcept>
#include <string>
using namespace ljeq;
void check(bool ok,std::source_location where=std::source_location::current()){if(!ok)throw std::runtime_error("room regression at "+std::to_string(where.line()));}
int main(){
    RoomControl ctl;
    check(ctl.publish({34,56,78})&&!ctl.publish({101,0,0})&&ctl.read()==RoomMix{34,56,78});
    for(unsigned rate:{44100u,48000u,96000u,192000u}){
        auto room=std::make_unique<SpatialRoom>(rate);
        const auto n=rate/20;
        std::vector<float> block(n*2);
        for(auto mix:{RoomMix{100,0,0},RoomMix{0,100,0},RoomMix{0,0,100}}){
            room->reset();
            std::fill(block.begin(),block.end(),0.f);
            room->process(block.data(),n,mix);
            block[0]=1;
            room->process(block.data(),n,mix);
            const auto arrival=unsigned((mix.front?.32:mix.rear?8.5:13.7)*.001*rate+.5);
            for(unsigned i=0;i<arrival;++i)check(block[i*2+1]==0);
            check(std::abs(block[arrival*2+1])>.005);
            if(mix.rear)check(block[arrival*2+1]==-block[arrival*2]);
        }
        for(unsigned i=0;i<block.size();++i)block[i]=(i%7<3)?1.f:-1.f;
        auto original=block,split=block;
        room->reset();room->process(block.data(),n,{});check(original==block);
        room->process(block.data(),n,{100,100,100});
        for(auto x:block)check(std::isfinite(x)&&std::abs(x)<=1);
        room->reset();
        for(unsigned i=0;i<n;i+=37)room->process(split.data()+2*i,std::min(37u,n-i),{100,100,100});
        check(split==block&&block!=original);
        room->process(block.data(),n,{});
        room->process(original.data(),n,{});
        // No stale reflections after transition to dry or a stream gap.
        std::fill(split.begin(),split.end(),0.f);
        room->process(split.data(),n,{100,100,100});
        for(auto x:split)check(x==0);
        room->process(block.data(),n,{100,100,100});
        room->reset();
        room->process(split.data(),n,{100,100,100});
        for(auto x:split)check(x==0);
        for(unsigned i=0;i<original.size();++i)check(original[i]==((i%7<3)?1.f:-1.f));
    }
    ljeq_settings_v1 s{};check(ljeq_defaults(&s,sizeof(s))==LJEQ_OK);
    ljeq_engine* raw=nullptr;check(ljeq_create(48000,2,&s,&raw)==LJEQ_OK);
    std::unique_ptr<ljeq_engine,decltype(&ljeq_destroy)> e(raw,ljeq_destroy);
    WaveFormat fmt{SampleType::ieee_float,48000,2,32,32,8};
    auto bridge=std::make_unique<StreamBridge<2,true>>(raw,fmt,fmt,1024);
    auto room=std::make_unique<SpatialRoom>(48000);
    std::vector<float> pcm(4096);
    for(unsigned i=0;i<2048;++i)pcm[2*i]=.25f;
    std::vector<uint8_t> bytes(2048*8);
    check(encode_wave_pcm(fmt,pcm,bytes,2048)&&bridge->push(bytes,2048));
    check(bridge->pull(bytes,1000,room.get(),{100,0,0})==LJEQ_OK);
    check(decode_wave_pcm(fmt,bytes,pcm,1000)&&pcm[1999]>.05f);
    check(bridge->pull(bytes,1600,room.get(),{100,75,55})==LJEQ_OK);
    check(decode_wave_pcm(fmt,bytes,pcm,1600)&&bridge->stats().missing_frames>0);
    for(unsigned i=2200;i<3200;++i)check(pcm[i]==0);
    std::cout<<"Spatial stereo, tap timing, headroom, dry path and adaptive render OK\n";
}
