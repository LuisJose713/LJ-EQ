#include <ljeq/hifi_multichannel.hpp>
#include <memory>
#include <stdexcept>
#include <iostream>
using namespace ljeq::hifi;
void check(bool b){if(!b)throw std::runtime_error("Hi-Fi regression");}
int main(){
    auto e=std::make_unique<Engine>();
    for(unsigned rate:{44100u,48000u,96000u,192000u})for(unsigned m=0;m<6;++m){
        auto c=defaults(static_cast<Mode>(m));check(!e->configure(rate,c,false));check(e->configure(rate,c,true));
        check(e->channels()==c.outputs);
        std::array<float,2> in{.1f,.05f};std::array<float,6> out{};
        for(unsigned i=0;i<rate/2;++i)check(e->process(in,out,1));
        const auto [main_count,sub_count]=layouts[m];
        if(sub_count){check(std::abs(out[c.channels[sub1].slot]-.075*std::pow(10.,-.3))<.0001);if(sub_count==2)check(out[c.channels[sub2].slot]==out[c.channels[sub1].slot]);}
        else {check(out[0]==in[0]&&out[1]==in[1]);if(main_count==4)check(std::abs(out[2]-.1*std::pow(10.,-.3))<.0001);}
        auto bad=c;bad.channels[front_r].slot=bad.channels[front_l].slot;check(!e->configure(rate,bad,true));
        check(e->channels()==c.outputs);check(!e->process(in,std::span(out).first(1),1));
        check(!e->process(out,out,1));
    }
    auto c=defaults(Mode::quad_dual);c.channels[sub2].invert=true;c.channels[sub2].delay_ms=10;
    check(e->configure(48000,c,true));std::array<float,2> in{.2f,.2f};std::array<float,6> out{};
    for(unsigned i=0;i<480;++i){check(e->process(in,out,1));check(out[5]==0);}
    for(unsigned i=0;i<48000;++i)check(e->process(in,out,1));
    check(std::abs(out[4]+out[5])<.0001&&out[4]>.09);
    c=defaults(Mode::quad);check(e->configure(48000,c,true));in={16,8};check(e->process(in,out,1));
    check(std::abs(out[0])<=.891251&&std::abs(out[0]-2*out[1])<.0001);
    in={NAN,INFINITY};check(e->process(in,out,1));check(out[0]==0&&out[1]==0);
    std::cout<<"OK: six Hi-Fi layouts, four sample rates, explicit mapping, dual sub delay/polarity and peak protection\n";
}
