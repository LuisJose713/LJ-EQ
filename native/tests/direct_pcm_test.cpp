#include <ljeq/direct_pcm.hpp>
#include <iostream>
#include <stdexcept>
#ifdef _WIN32
#include "../windows/exclusive_pcm_output.hpp"
#endif
using namespace ljeq;
void check(bool v){if(!v)throw std::runtime_error("direct PCM regression");}
int main(){
    std::array<uint8_t,1024> input{},output{};
    uint32_t rng=0x7137a991u;
    unsigned cases=0;
    for(unsigned rate:{44100u,48000u,88200u,96000u,176400u,192000u})
      for(unsigned ch:{1u,2u})for(unsigned bits:{16u,24u,32u})for(unsigned valid:{16u,24u,32u}){
        if(valid>bits)continue;
        const WaveFormat f{SampleType::pcm_integer,rate,uint16_t(ch),uint16_t(bits),uint16_t(valid),uint16_t(ch*bits/8)};
        std::array<uint8_t,40> desc{};WaveFormat parsed{};
        check(direct_pcm_descriptor(f,desc)&&parse_wave_format(desc,parsed)&&parsed==f);
        for(auto& v:input){rng^=rng<<13;rng^=rng>>17;rng^=rng<<5;v=uint8_t(rng);}
        const auto frames=input.size()/f.frame_bytes,bytes=frames*f.frame_bytes;
        output.fill(0);
        check(copy_direct_pcm(f,f,input,output,frames)&&std::equal(input.begin(),input.begin()+bytes,output.begin()));
        const auto saved=output;auto wrong=f;wrong.rate=rate==44100?48000:44100;
        check(!copy_direct_pcm(f,wrong,input,output,frames)&&output==saved);
        check(!copy_direct_pcm(f,f,std::span(input).first(bytes-1),output,frames)&&output==saved);
        check(!copy_direct_pcm(f,f,input,std::span(output).first(bytes-1),frames)&&output==saved);
        check(copy_direct_pcm(f,f,{}, {},0));
        ++cases;
    }
    WaveFormat invalid{SampleType::ieee_float,48000,2,32,32,8};
    std::array<uint8_t,40> d{};check(!direct_pcm_descriptor(invalid,d));
    invalid.type=SampleType::pcm_integer;invalid.frame_bytes=0;
    check(!copy_direct_pcm(invalid,invalid,input,output,1));
#ifdef _WIN32
    // No audio hardware, COM initialization or device activation in CI.
    studio_ui::ExclusivePcmOutput endpoint;
    check(endpoint.packet_frames()==0&&endpoint.open(nullptr,invalid,false)==E_INVALIDARG);
    check(endpoint.start()==E_INVALIDARG&&endpoint.submit(input,invalid)==E_INVALIDARG);
    endpoint.stop();
#endif
    std::cout<<"OK: "<<cases<<" exact descriptors and byte-preserving integer PCM cases; mismatch and short-buffer rejection\n";
}
