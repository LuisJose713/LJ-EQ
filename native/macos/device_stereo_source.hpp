#pragma once
#include <cmath>
#include <cstddef>
#include <span>
namespace ljeq::macos {
// A device-scoped tap exposes the actual physical stream. The existing Hi-Fi
// DSP accepts stereo program material only. Never silently discard samples
// from any other source channel; fail closed on nonzero or nonfinite content.
// This function does not downmix discrete surround sound.
inline bool extract_stereo(std::span<const float> interleaved,unsigned channels,
                           unsigned frames,std::span<float> stereo) noexcept {
    if(channels<2||channels>6||frames==0||frames>8192||
       interleaved.size()!=std::size_t(frames)*channels||
       stereo.size()!=std::size_t(frames)*2)return false;
    for(unsigned f=0;f<frames;++f){
        const auto base=std::size_t(f)*channels;
        for(unsigned c=0;c<channels;++c){
            const auto v=interleaved[base+c];
            if(!std::isfinite(v)||(c>=2&&v!=0.f))return false;
        }
        stereo[2*f]=interleaved[base];stereo[2*f+1]=interleaved[base+1];
    }
    return true;
}
}
