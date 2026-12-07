#include "channel_tone.hpp"
#include <array>
#include <iostream>
#include <stdexcept>
using ljeq::macos::ChannelTone;
void check(bool v){if(!v)throw std::runtime_error("channel tone");}
int main(){
 for(unsigned rate:{44100u,48000u,88200u,96000u,176400u,192000u})
 for(unsigned ch=2;ch<=6;++ch)for(unsigned slot=0;slot<ch;++slot)for(bool bass:{false,true}){
    ChannelTone tone;check(!tone.prepare(rate,ch,ch,bass));check(tone.prepare(rate,ch,slot,bass));
    std::array<float,127*6> buffer{};auto pcm=std::span(buffer).first(127*ch);
    float peak=0;bool first=true;
    while(!tone.done()){
        check(tone.render(pcm,127));
        if(first){check(pcm[slot]==0);first=false;}
        for(unsigned i=0;i<127;++i)for(unsigned c=0;c<ch;++c){
            const float v=pcm[i*ch+c];check(std::isfinite(v)&&std::abs(v)<=.0100001f);
            if(c!=slot)check(v==0);else peak=std::max(peak,std::abs(v));
        }
    }
    check(peak>.009f&&tone.emitted_frames()==rate);
    check(tone.render(pcm,127)&&std::all_of(pcm.begin(),pcm.end(),[](float v){return v==0;}));
 }
 std::cout<<"OK: 240 single-channel tone combinations, amplitude, isolation and duration\n";
}
