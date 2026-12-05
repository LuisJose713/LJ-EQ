#include <ljeq/bass_output.hpp>
#include <iostream>
#include <stdexcept>
#include <vector>
using namespace ljeq;
void check(bool ok){if(!ok)throw std::runtime_error("bass output regression");}
std::array<uint8_t,40> format(uint32_t rate,uint32_t mask){
    std::array<uint8_t,40> b{};auto put=[&](unsigned p,uint32_t v,unsigned n){for(unsigned i=0;i<n;++i)b[p+i]=uint8_t(v>>(8*i));};
    unsigned ch=std::popcount(mask);put(0,0xfffe,2);put(2,ch,2);put(4,rate,4);put(8,rate*ch*4,4);put(12,ch*4,2);put(14,32,2);put(16,22,2);put(18,32,2);put(20,mask,4);put(24,3,4);
    constexpr uint8_t tail[]={0,0,0x10,0,0x80,0,0,0xaa,0,0x38,0x9b,0x71};std::copy_n(tail,12,b.begin()+28);return b;
}
int main(){
    unsigned cases=0;
    for(uint32_t rate:{44100u,48000u,96000u,192000u})for(unsigned subset=0;subset<32;++subset){
        constexpr uint32_t optional[]={4,16,32,512,1024};uint32_t mask=11;for(unsigned i=0;i<5;++i)if(subset&(1u<<i))mask|=optional[i];
        auto b=format(rate,mask);BassLayout l{};check(parse_bass_layout(b,l)&&l.rate==rate&&l.channels==unsigned(std::popcount(mask))&&l.slots[2]==(mask&4?3u:2u));
        BassOutput out;BassManager::Config c{};c.trim_db={0,0,0};check(!out.configure(rate,l,c,false)&&!out.configure(32000,l,c,true));check(out.configure(rate,l,c,true));
        BassManager ref;check(ref.configure(rate,c));std::vector<float> input(256*2),output(256*l.channels+1,99);BassOutput::Stats stats{};
        for(unsigned k=0;k<5;++k){for(unsigned f=0;f<256;++f){input[2*f]=std::sin((k*256+f)*.07);input[2*f+1]=std::cos((k*256+f)*.13);}
            check(out.process(input,output,256,false,stats));
            for(unsigned f=0;f<256;++f){auto v=ref.process(input[2*f],input[2*f+1]);for(unsigned j=0;j<l.channels;++j){float expected=0;for(unsigned p=0;p<3;++p)if(l.slots[p]==j)expected=v.pcm[p];check(output[f*l.channels+j]==expected);}}check(output.back()==99);}
        auto copy=output;auto before=stats;check(!out.process(input,std::span(output).first(4),256,false,stats)&&copy==output&&before.main_min_gain==stats.main_min_gain);
        check(!out.process(output,output,1,false,stats)&&copy==output);
        check(out.process({},output,256,true,stats));for(unsigned f=0;f<256;++f){auto v=ref.process(0,0);for(unsigned p=0;p<3;++p)check(output[f*l.channels+l.slots[p]]==v.pcm[p]);}
        check(out.reset());++cases;
    }
    BassLayout l{};auto b=format(48000,0x63f);check(parse_bass_layout(b,l));
    for(unsigned n=0;n<40;++n)check(!parse_bass_layout(std::span(b).first(n),l));
    for(uint32_t mask:{0u,3u,7u,0x80bu}){auto bad=format(48000,mask);check(!parse_bass_layout(bad,l));}
    for(unsigned p:{0u,2u,8u,12u,14u,16u,18u,24u,39u}){auto bad=b;bad[p]^=1;check(!parse_bass_layout(bad,l));}
    std::cout<<"OK: "<<cases<<" explicit layouts/rates, exact logical mapping, silent tails, untouched extra channels, malformed formats and buffer guards\n";
}
