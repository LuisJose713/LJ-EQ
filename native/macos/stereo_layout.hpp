#pragma once
#include <array>
#include <span>
#include <cstddef>
#include <algorithm>
namespace ljeq::macos {
// Portable Float32 channel packing. HAL layout and byte sizes are checked
// by the caller. No allocation, I/O or locking in the audio callback.
inline bool pack_stereo(std::span<const float> left,std::span<const float> right,std::span<float> interleaved) noexcept {
    if(left.size()!=right.size()||interleaved.size()%2||left.size()!=interleaved.size()/2)return false;
    for(std::size_t i=0;i<left.size();++i){interleaved[2*i]=left[i];interleaved[2*i+1]=right[i];}
    return true;
}
inline bool unpack_stereo(std::span<const float> interleaved,std::span<float> left,std::span<float> right) noexcept {
    if(left.size()!=right.size()||interleaved.size()%2||left.size()!=interleaved.size()/2)return false;
    for(std::size_t i=0;i<left.size();++i){left[i]=interleaved[2*i];right[i]=interleaved[2*i+1];}
    return true;
}
}
