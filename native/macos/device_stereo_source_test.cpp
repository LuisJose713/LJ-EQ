#include "device_stereo_source.hpp"
#include <array>
#include <limits>
#include <iostream>
#include <stdexcept>
using ljeq::macos::extract_stereo;
void check(bool v){if(!v)throw std::runtime_error("device stereo extraction");}
int main(){
    std::array<float,8192*6> source{};
    std::array<float,8192*2> stereo{};
    for(unsigned ch=2;ch<=6;++ch)for(unsigned frames:{1u,63u,256u,8192u}){
        auto in=std::span(source).first(frames*ch);
        auto out=std::span(stereo).first(frames*2);
        for(unsigned i=0;i<frames;++i){
            in[i*ch]=.25f;in[i*ch+1]=-.125f;
            for(unsigned c=2;c<ch;++c)in[i*ch+c]=0.f;
        }
        check(extract_stereo(in,ch,frames,out));
        for(unsigned i=0;i<frames;++i)check(out[i*2]==.25f&&out[i*2+1]==-.125f);
        for(unsigned c=2;c<ch;++c){
            in[(frames-1)*ch+c]=.000001f;
            check(!extract_stereo(in,ch,frames,out));
            in[(frames-1)*ch+c]=0;
        }
        in[0]=std::numeric_limits<float>::quiet_NaN();
        check(!extract_stereo(in,ch,frames,out));in[0]=.25f;
        check(!extract_stereo(in,ch,frames,out.first(out.size()-1)));
    }
    check(!extract_stereo({},1,1,{}));
    check(!extract_stereo({},7,1,{}));
    check(!extract_stereo({},2,0,{}));
    std::cout<<"OK: 20 source layouts/blocks, discrete channel rejection, finite PCM and lengths\n";
}
