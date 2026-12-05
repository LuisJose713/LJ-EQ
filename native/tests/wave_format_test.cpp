#include <ljeq/wave_format.hpp>
#include <iostream>
#include <stdexcept>
#include <vector>
#include <limits>
using namespace ljeq;
void check(bool ok){if(!ok)throw std::runtime_error("wave format regression");}
std::vector<std::uint8_t> make(unsigned tag,unsigned channels,unsigned bits,unsigned valid,unsigned rate){
    bool ext=tag==0xfffe;std::vector<std::uint8_t>b(ext?40:18);
    auto put=[&](unsigned pos,unsigned val,unsigned n){for(unsigned j=0;j<n;++j)b[pos+j]=static_cast<std::uint8_t>(val>>(8*j));};
    put(0,tag,2);put(2,channels,2);put(4,rate,4);put(8,rate*channels*(bits/8),4);put(12,channels*(bits/8),2);put(14,bits,2);put(16,ext?22:0,2);
    if(ext){put(18,valid,2);put(20,channels==1?4:3,4);put(24,1,4);const std::uint8_t tail[]={0,0,0x10,0,0x80,0,0,0xaa,0,0x38,0x9b,0x71};std::copy(std::begin(tail),std::end(tail),b.begin()+28);}return b;
}
int main(){
    unsigned cases=0;WaveFormat f{};
    for(unsigned rate:{44100u,48000u,88200u,96000u,176400u,192000u})for(unsigned ch:{1u,2u})for(unsigned bits:{16u,24u,32u})for(unsigned valid:{16u,24u,32u})if(valid<=bits){
        auto b=make(0xfffe,ch,bits,valid,rate);check(parse_wave_format(b,f)&&f.valid_bits==valid&&f.container_bits==bits&&f.channels==ch&&f.rate==rate);
        std::vector<std::uint8_t> input(f.frame_bytes*2);const unsigned bytes=bits/8;for(unsigned c=0;c<ch;++c){input[c*bytes+bytes-1]=0x80;input[(ch+c)*bytes+bytes-1]=0x40;}float out[4]{};check(decode_wave_pcm(f,input,out,2));for(unsigned c=0;c<ch;++c)check(out[c]==-1&&out[ch+c]==.5f);++cases;
    }
    auto b=make(0xfffe,2,32,32,48000);b[24]=3;check(parse_wave_format(b,f)&&f.type==SampleType::ieee_float);
    std::uint8_t floats[]={0,0,0,0x3f,0,0,0xc0,0x7f};float out[2]{};check(decode_wave_pcm(f,floats,out,1)&&out[0]==.5f&&out[1]==0);check(!decode_wave_pcm(f,floats,out,2));
    for(unsigned n=0;n<40;++n)check(!parse_wave_format(std::span(b.data(),n),f));
    b[28]=1;check(!parse_wave_format(b,f));b[28]=0;b[20]=4;check(!parse_wave_format(b,f));b[20]=3;b[12]=1;check(!parse_wave_format(b,f));
    b=make(1,2,24,24,48000);check(parse_wave_format(b,f));std::uint8_t x[]={0,0,0x80,0xff,0xff,0x7f};check(decode_wave_pcm(f,x,out,1)&&out[0]==-1&&std::abs(out[1]-(1.f-1.f/8388608))<1e-7);
    b=make(3,2,32,32,48000);check(parse_wave_format(b,f));b=make(1,6,16,16,48000);check(!parse_wave_format(b,f));
    std::cout<<"OK: "<<cases<<" extensible PCM configurations, float/signed conversion, malformed descriptors and buffer bounds\n";
}
