#include <ljeq/bass_output.hpp>
#include <iostream>
#include <limits>
#include <stdexcept>
#include <vector>
#include <memory>
using namespace ljeq;
void check(bool b){if(!b)throw std::runtime_error("speaker alignment regression");}
int main(){
    for(unsigned rate:{44100u,48000u,96000u,192000u}){
        auto a=std::make_unique<SpeakerAlignment>();
        check(a->configure(rate,{0,3,10}));const auto d=a->delay_frames();
        for(unsigned c=0;c<3;++c)check(std::abs(double(d[c])-(10.-std::array<double,3>{0,3,10}[c])*rate/343.)<=.5);
        for(unsigned i=0;i<20000;++i){auto y=a->process(i%7000==0?std::array<float,3>{.25f,-.5f,.125f}:std::array<float,3>{});for(unsigned c=0;c<3;++c)check(y[c]==(i>=d[c]&&(i-d[c])%7000==0?std::array<float,3>{.25f,-.5f,.125f}[c]:0.f));}
        check(!a->configure(rate,{0,0,11})&&!a->configure(rate,{0,-1,0})&&!a->configure(rate,{0,0,std::numeric_limits<double>::quiet_NaN()})&&a->delay_frames()==d);
        a->reset();check(a->process({0,0,0})==std::array<float,3>{});
        check(a->configure(rate,{2,2,2})&&a->delay_frames()==std::array<unsigned,3>{});check(a->process({.25f,.5f,-.125f})==std::array<float,3>{.25f,.5f,-.125f});
        auto ref=std::make_unique<BassManager>();auto aligned=std::make_unique<BassOutput>();
        BassManager::Config c{};c.trim_db={6,0,6};check(ref->configure(rate,c));c.distance_m={0,3,10};
        BassLayout layout{};check(bass_layout(rate,8,0x63f,layout)&&aligned->configure(rate,layout,c,true)&&aligned->delay_frames()==d);
        std::vector<std::array<float,3>> history;history.reserve(20000);
        std::array<float,128> input{};std::array<float,512> output{};BassOutput::Stats stats{};
        for(unsigned block=0;block<300;++block){
            for(unsigned f=0;f<64;++f){const unsigned i=block*64+f;input[2*f]=std::sin(i*.07);input[2*f+1]=std::cos(i*.011);history.push_back(ref->process(input[2*f],input[2*f+1]).pcm);}
            check(aligned->process(input,output,64,false,stats));
            for(unsigned f=0;f<64;++f){const unsigned i=block*64+f;for(unsigned slot=0;slot<8;++slot){float expected=0;for(unsigned c=0;c<3;++c)if(slot==layout.slots[c]&&i>=d[c])expected=history[i-d[c]][c];check(output[f*8+slot]==expected&&std::abs(expected)<=1);}}
        }
        check(aligned->reset()&&aligned->delay_frames()==d&&aligned->process({},output,64,true,stats));for(float v:output)check(v==0);
    }
    std::cout<<"OK: exact distance delays, half-sample rounding, ring wrap, reset and mapped 2.1 output at four rates\n";
}
