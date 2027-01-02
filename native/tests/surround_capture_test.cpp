#include <ljeq/stream_bridge.hpp>
#include <ljeq/route_policy.hpp>
#include <memory>
#include <iostream>
#include <source_location>
#include <stdexcept>
#include <string>
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
using namespace ljeq;
void check(bool ok,std::source_location at=std::source_location::current()){
    if(!ok)throw std::runtime_error("surround capture line "+std::to_string(at.line()));
}
auto descriptor(unsigned mask,unsigned rate,unsigned bits,unsigned subtype){
    std::array<uint8_t,40> b{};
    auto put=[&](unsigned i,unsigned v,unsigned n){
        for(unsigned k=0;k<n;++k)b[i+k]=static_cast<uint8_t>(v>>(8*k));
    };
    put(0,0xfffe,2);put(2,6,2);put(4,rate,4);put(8,rate*6*(bits/8),4);
    put(12,6*(bits/8),2);put(14,bits,2);put(16,22,2);put(18,bits,2);put(20,mask,4);put(24,subtype,4);
    const uint8_t tail[]={0,0,0x10,0,0x80,0,0,0xaa,0,0x38,0x9b,0x71};
    std::copy(std::begin(tail),std::end(tail),b.begin()+28);return b;
}
int main(){
    WaveFormat f{};
    for(unsigned mask:{0u,3u,0x1fu,0x63fu,0x3fu|0x80000000u})
        check(!parse_wave_format(descriptor(mask,48000,32,3),f,true));
    for(unsigned mask:{0x3fu,0x60fu})for(unsigned rate:{44100u,48000u,96000u,192000u}){
        for(unsigned bits:{16u,24u,32u}){
            check(parse_wave_format(descriptor(mask,rate,bits,1),f,true));
            std::array<uint8_t,24> raw{};raw[6*bits/8-1]=0x40;
            float samples[6]{};
            check(!decode_wave_pcm(f,raw,samples,1));
            check(decode_wave_pcm(f,raw,samples,1,true)&&samples[5]==.5f&&samples[4]==0);
        }
        auto bytes=descriptor(mask,rate,32,3);
        check(!parse_wave_format(bytes,f)&&parse_wave_format(bytes,f,true));
        check(surround51(f)&&f.surround_mask==mask);
        const WaveFormat out{SampleType::ieee_float,rate,2,32,32,8};
        Endpoint in{L"in",L"cable",Flow::capture,f,true},sink{L"out",L"USB",Flow::render,out,true};
        check(cable_compatible(in,sink)&&!cable_compatible(sink,in));
        auto other=sink;other.mix->rate=rate==48000?44100:48000;check(!cable_compatible(in,other));
        other=sink;other.mix->channels=1;other.mix->frame_bytes=4;check(!cable_compatible(in,other));
        auto adapter=std::make_unique<SurroundCapture>(f);
        constexpr unsigned n=512;
        std::array<float,n*2> pcm{};
        std::array<uint8_t,n*24> data{};
        check(!adapter->render({},pcm,n,false,{}));
        check(!adapter->render(data,pcm,n+1,true,{}));
        check(!adapter->render(data,pcm,n,false,{101,0,0}));
        for(unsigned ch=0;ch<6;++ch){
            adapter->reset();data.fill(0);data[4*ch+3]=0x3f; // impulse at +0.5
            check(adapter->render(data,pcm,n,false,{}));
            if(ch==2||ch==3)check(pcm[0]>0&&pcm[0]==pcm[1]);
            else check(pcm[ch%2]>.12f&&pcm[1-ch%2]==0);
            if(ch==2||ch==3)continue;
            const RoomMix wet{100,100,0};
            for(unsigned i=0;i<9;++i)check(adapter->render({},pcm,n,true,wet));
            check(adapter->render(data,pcm,n,false,wet));
            unsigned delay=unsigned(rate*(ch<2?.00032:mask==0x60f?.00065:.00054)+.5);
            for(unsigned i=0;i<delay;++i)check(pcm[2*i+1-ch%2]==0);
            check(pcm[2*delay+1-ch%2]>.0001f);
            adapter->reset();check(adapter->render({},pcm,n,true,wet));
            for(float x:pcm)check(x==0);
        }
        ljeq_settings_v1 settings{};check(ljeq_defaults(&settings,sizeof(settings))==LJEQ_OK);
        ljeq_engine* raw=nullptr;check(ljeq_create(rate,2,&settings,&raw)==LJEQ_OK);
        std::unique_ptr<ljeq_engine,decltype(&ljeq_destroy)> engine(raw,ljeq_destroy);
        auto bridge=std::make_unique<StreamBridge<2,true>>(raw,f,out,512,adapter.get());
        check(bridge->ready());
        auto wrong=f;wrong.surround_mask=mask==0x3f?0x60f:0x3f;
        check(!std::make_unique<StreamBridge<2,true>>(raw,wrong,out,512,adapter.get())->ready());
        data.fill(0);
        for(unsigned i=0;i<n;++i)data[24*i+11]=0x3f;
        check(bridge->push(data,n)&&bridge->push(data,n));
        check(bridge->pull(data,n)==LJEQ_OK&&decode_wave_pcm(out,data,pcm,n));
        check(std::abs(pcm[500]-.125f)<1e-5&&pcm[500]==pcm[501]);
    }
    std::cout<<"Discrete 5.1 capture, masks, six impulses, stereo fold and adaptive DSP OK\n";
}
