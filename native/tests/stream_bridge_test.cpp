#include <ljeq/stream_bridge.hpp>
#include <iostream>
#include <memory>
#include <stdexcept>
#include <numbers>
using namespace ljeq;
void check(bool x){if(!x)throw std::runtime_error("stream bridge regression");}
void dither_test(){
    const WaveFormat f16{SampleType::pcm_integer,48000,2,16,16,4};
    const WaveFormat f24{SampleType::pcm_integer,48000,2,24,24,6};
    const WaveFormat fl{SampleType::ieee_float,48000,2,32,32,8};
    check(dither_supported(f16)&&dither_supported(f24)&&!dither_supported(fl));
    constexpr unsigned frames=1024;
    std::array<float,frames*2> zero{};
    std::array<uint8_t,frames*6> bytes{};
    PcmDither d;
    double sum[2]{},power[2]{};
    unsigned different=0;
    for(unsigned batch=0;batch<64;++batch){
        check(encode_wave_pcm(f16,zero,std::span<uint8_t>(bytes).first(frames*4),frames,&d,frames));
        for(unsigned i=0;i<frames;++i){
            int sample[2]{};
            for(unsigned ch=0;ch<2;++ch){
                const auto offset=i*4+ch*2;
                const unsigned raw=bytes[offset]|(unsigned(bytes[offset+1])<<8);
                sample[ch]=raw>=32768?int(raw)-65536:int(raw);
                check(std::abs(sample[ch])<=1);
                sum[ch]+=sample[ch];power[ch]+=sample[ch]*sample[ch];
            }
            different+=sample[0]!=sample[1];
        }
    }
    for(unsigned ch=0;ch<2;++ch){
        check(std::abs(sum[ch]/(64.0*frames))<.02);
        check(power[ch]/(64.0*frames)>.20&&power[ch]/(64.0*frames)<.30);
    }
    check(different>1000);
    check(encode_wave_pcm(f16,zero,std::span<uint8_t>(bytes).first(frames*4),frames,&d,0));
    for(unsigned i=0;i<frames*4;++i)check(bytes[i]==0);
    check(encode_wave_pcm(f24,zero,bytes,frames,&d,frames));
    check(encode_wave_pcm(fl,zero,std::span<uint8_t>(bytes).first(0),0,&d,0));
}
int main(){
    dither_test();
    ljeq_settings_v1 s{};check(ljeq_defaults(&s,sizeof(s))==LJEQ_OK);ljeq_engine* raw=nullptr;
    check(ljeq_create(48000,2,&s,&raw)==LJEQ_OK);std::unique_ptr<ljeq_engine,decltype(&ljeq_destroy)> e(raw,ljeq_destroy);
    WaveFormat in{SampleType::pcm_integer,48000,2,24,24,6},out{SampleType::ieee_float,48000,2,32,32,8};
    StreamBridge<2> bridge(e.get(),in,out);check(bridge.ready());
    constexpr size_t n=4800;std::array<float,n*2> tone{},received{};std::array<uint8_t,n*6> input{};std::array<uint8_t,n*8> output{};
    for(size_t i=0;i<n;++i)tone[i*2]=.25f*std::sin(2*std::numbers::pi*8000*i/48000);
    check(encode_wave_pcm(in,tone,input,n));check(bridge.push(input,n));check(bridge.pull(output,n)==LJEQ_OK);check(decode_wave_pcm(out,output,received,n));
    for(size_t i=0;i<n*2;++i)check(std::abs(tone[i]-received[i])<1e-6);
    s.bands[6].gain_db=-6;check(ljeq_submit(e.get(),&s)==LJEQ_OK);
    check(bridge.push(input,n)&&bridge.pull(output,n)==LJEQ_OK&&decode_wave_pcm(out,output,received,n));
    double a=0,b=0;for(size_t i=n/2;i<n;++i){a+=double(tone[i*2])*tone[i*2];b+=double(received[i*2])*received[i*2];check(received[i*2+1]==0);}
    check(std::abs(10*std::log10(b/a)+6)<.001);
    check(bridge.pull(output,64)==LJEQ_OK&&decode_wave_pcm(out,output,received,64));for(size_t i=0;i<128;++i)check(received[i]==0);
    check(bridge.stats().missing_frames==64);check(bridge.push({},16,true));check(bridge.pull(output,16)==LJEQ_OK);
    check(!bridge.push({},1));check(bridge.pull({},1)==LJEQ_INVALID);
    WaveFormat invalid=out;invalid.rate=44100;StreamBridge<2> mismatch(e.get(),in,invalid);check(!mismatch.ready());
    // Matching the two endpoints is insufficient if the engine has a
    // different interleaved layout or was prepared for a different clock.
    const WaveFormat mono{SampleType::ieee_float,48000,1,32,32,4};
    auto wrong_channels=std::make_unique<StreamBridge<1>>(e.get(),mono,mono);
    check(!wrong_channels->ready()&&!wrong_channels->push({},1,true)&&wrong_channels->pull(output,1)==LJEQ_INVALID);
    auto wrong_rate=std::make_unique<StreamBridge<2,true>>(e.get(),invalid,invalid,960);
    check(!wrong_rate->ready()&&!wrong_rate->push({},1,true)&&wrong_rate->pull(output,1)==LJEQ_INVALID);
    unsigned cases=0;for(unsigned bits:{16u,24u,32u})for(unsigned valid:{16u,24u,32u})if(valid<=bits){
        WaveFormat f{SampleType::pcm_integer,48000,2,static_cast<uint16_t>(bits),static_cast<uint16_t>(valid),static_cast<uint16_t>(2*bits/8)};
        float x[]={-1,.5f,1,0},y[4]{};uint8_t bytes[16]{};check(encode_wave_pcm(f,x,bytes,2)&&decode_wave_pcm(f,bytes,y,2));check(y[0]==-1&&y[1]==.5f&&std::abs(y[2]-1)<.00004&&y[3]==0);++cases;
    }
    std::cout<<"OK: live bridge -6 dB at 8 kHz, stereo isolation, silence on underrun, "<<cases<<" output integer formats\n";
}
