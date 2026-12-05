#include <ljeq/stream_bridge.hpp>
#include <iostream>
#include <memory>
#include <stdexcept>
#include <vector>
using namespace ljeq;
void check(bool ok){if(!ok)throw std::runtime_error("adaptive bridge regression");}
int main(){
    ljeq_settings_v1 s{};check(ljeq_defaults(&s,sizeof(s))==LJEQ_OK);
    ljeq_engine* raw=nullptr;check(ljeq_create(48000,2,&s,&raw)==LJEQ_OK);
    std::unique_ptr<ljeq_engine,decltype(&ljeq_destroy)> e(raw,ljeq_destroy);
    WaveFormat in{SampleType::pcm_integer,48000,2,24,24,6},out{SampleType::ieee_float,48000,2,32,32,8};
    constexpr std::size_t block=480,target=1024;
    auto bridge=std::make_unique<StreamBridge<2,true>>(e.get(),in,out,target);check(bridge->ready());
    std::vector<float> x((target+block+2)*2),y(block*2);
    std::vector<uint8_t> bytes(x.size()*3),result(y.size()*4);
    std::size_t index=0;double clock=0,flat_power=0,eq_power=0;std::size_t flat_n=0,eq_n=0;
    auto feed=[&](std::size_t n){for(std::size_t i=0;i<n;++i,++index)x[2*i]=.2f*std::sin(2*std::numbers::pi*8000*index/48000);check(encode_wave_pcm(in,x,bytes,n)&&bridge->push(bytes,n));};
    check(bridge->pull(result,block)==LJEQ_OK&&decode_wave_pcm(out,result,y,block));for(float v:y)check(v==0);
    feed(target);
    for(int i=0;i<2000;++i){
        clock+=block*1.0003;auto n=static_cast<std::size_t>(clock);clock-=n;
        // Simulate variable packet boundaries, not physical scheduling latency.
        feed(n/3);feed(n-n/3);
        if(i==1000){s.bands[6].gain_db=-6;check(ljeq_submit(e.get(),&s)==LJEQ_OK);}
        check(bridge->pull(result,block)==LJEQ_OK&&decode_wave_pcm(out,result,y,block));
        for(std::size_t j=0;j<block;++j){check(y[2*j+1]==0);if(i>500&&i<1000){flat_power+=double(y[2*j])*y[2*j];++flat_n;}if(i>1500){eq_power+=double(y[2*j])*y[2*j];++eq_n;}}
    }
    const auto stats=bridge->stats();check(stats.dropped_frames==0&&stats.missing_frames==block&&stats.primed);
    const double db=10*std::log10((eq_power/eq_n)/(flat_power/flat_n));check(std::abs(db+6)<.03);
    check(std::abs(stats.correction_ppm-300)<25);
    // An actual shortage must output zero after the available frames.
    bool starved=false;for(int i=0;i<20;++i){auto before=bridge->stats().missing_frames;check(bridge->pull(result,block)==LJEQ_OK&&decode_wave_pcm(out,result,y,block));auto lost=bridge->stats().missing_frames-before;if(lost){for(std::size_t j=(block-lost)*2;j<block*2;++j)check(y[j]==0);starved=true;break;}}
    check(starved&&!bridge->stats().primed);feed(target+block+1);check(bridge->pull(result,block)==LJEQ_OK&&bridge->stats().primed);
    std::cout<<"OK: 20 s synthetic adaptive PCM bridge, 8 kHz change "<<db<<" dB, correction "<<stats.correction_ppm<<" ppm, startup and refill silence\n";
}
