#include <ljeq/stream_bridge.hpp>
#include <iostream>
#include <memory>
#include <stdexcept>
#include <numbers>
using namespace ljeq;
void check(bool x){if(!x)throw std::runtime_error("stream bridge regression");}
void transparency(){
    // Exact 24-bit roundtrip over all signed values, batched at the converter.
    const WaveFormat f{SampleType::pcm_integer,192000,1,24,24,3};
    std::array<uint8_t,4096*3> input{},output{};std::array<float,4096> pcm{};
    for(uint32_t base=0;base<0x1000000u;base+=4096){
        for(unsigned i=0;i<4096;++i){const auto v=base+i;for(unsigned b=0;b<3;++b)input[i*3+b]=uint8_t(v>>(8*b));}
        check(decode_wave_pcm(f,input,pcm,4096)&&encode_wave_pcm(f,pcm,output,4096)&&input==output);
    }
    const WaveFormat stereo{SampleType::pcm_integer,48000,2,16,16,4};
    std::array<float,2048> zero{};std::array<uint8_t,4096> bytes{};
    PcmDither d;double sum[2]{},power[2]{};unsigned different=0;
    for(unsigned k=0;k<64;++k){
        check(encode_wave_pcm(stereo,zero,bytes,1024,&d,1024));
        for(unsigned i=0;i<1024;++i){int v[2]{};for(unsigned ch=0;ch<2;++ch){const auto j=i*4+ch*2;const int u=bytes[j]|(int(bytes[j+1])<<8);v[ch]=u>=32768?u-65536:u;check(std::abs(v[ch])<=1);sum[ch]+=v[ch];power[ch]+=v[ch]*v[ch];}different+=v[0]!=v[1];}
    }
    for(unsigned ch=0;ch<2;++ch){check(std::abs(sum[ch]/65536)<.02);check(power[ch]/65536>.20&&power[ch]/65536<.30);}
    check(different>1000);
    check(encode_wave_pcm(stereo,zero,bytes,1024,&d,0));for(auto b:bytes)check(b==0);
    const WaveFormat floats{SampleType::ieee_float,48000,2,32,32,8};check(!dither_supported(floats));
}
// Neutral, single-clock PCM path. No adaptive SRC or dither; byte identity
// here is a synthetic regression, not proof of OS/DAC bit-perfect playback.
void neutral_pcm(){
    constexpr unsigned n=1024;
    std::array<uint8_t,n*6> input{},output{};
    uint32_t rng=0x12345678u;
    for(unsigned rate:{44100u,48000u,88200u,96000u,176400u,192000u}){
        for(unsigned channels:{1u,2u}){
            ljeq_settings_v1 s{};check(ljeq_defaults(&s,sizeof(s))==LJEQ_OK);
            s.bypass=1;s.mode=LJEQ_STEREO;s.balance=0;s.width=100;
            ljeq_engine* raw=nullptr;
            check(ljeq_create(rate,channels,&s,&raw)==LJEQ_OK);
            std::unique_ptr<ljeq_engine,decltype(&ljeq_destroy)> e(raw,ljeq_destroy);
            check(ljeq_configure_limiter(raw,0,-1,100)==LJEQ_OK);
            const WaveFormat fmt{SampleType::pcm_integer,rate,static_cast<uint16_t>(channels),24,24,static_cast<uint16_t>(channels*3)};
            const auto verify=[&](auto& bridge){
                const auto count=n*fmt.frame_bytes;
                for(unsigned i=0;i<count;++i){rng^=rng<<13;rng^=rng>>17;rng^=rng<<5;input[i]=uint8_t(rng);}
                check(bridge.ready()&&bridge.push(std::span(input).first(count),n)&&bridge.pull(std::span(output).first(count),n)==LJEQ_OK);
                check(std::equal(input.begin(),input.begin()+count,output.begin()));
            };
            if(channels==1){auto b=std::make_unique<StreamBridge<1>>(raw,fmt,fmt);verify(*b);}
            else {auto b=std::make_unique<StreamBridge<2>>(raw,fmt,fmt);verify(*b);}
        }
    }
}
int main(){
    transparency();neutral_pcm();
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
