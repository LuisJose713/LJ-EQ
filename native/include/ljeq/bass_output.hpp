#pragma once
#include <ljeq/bass_manager.hpp>
#include <bit>
#include <cstdint>
#include <span>
namespace ljeq {
// Explicit WAVEFORMATEXTENSIBLE float32 layout, limited to 2.1 through 7.1
// speaker positions. The existing mono/stereo parser is unchanged.
struct BassLayout {
    uint32_t rate=0,mask=0;
    unsigned channels=0;
    std::array<unsigned,3> slots{}; // FL, FR, LFE
};
inline bool bass_layout(uint32_t rate,unsigned channels,uint32_t mask,BassLayout& out) noexcept {
    constexpr uint32_t required=0x0b,allowed=0x63f;
    if(rate<44100||rate>192000||channels<3||channels>8||(mask&required)!=required||(mask&~allowed)||unsigned(std::popcount(mask))!=channels)return false;
    out={rate,mask,channels,{0,1,unsigned(std::popcount(mask&7u))}};return true;
}
inline bool parse_bass_layout(std::span<const uint8_t> bytes,BassLayout& out) noexcept {
    if(bytes.size()<40)return false;
    auto u16=[&](unsigned i){return unsigned(bytes[i])|(unsigned(bytes[i+1])<<8);};
    auto u32=[&](unsigned i){return uint32_t(u16(i))|(uint32_t(u16(i+2))<<16);};
    const auto channels=u16(2),rate=u32(4);
    if(u16(0)!=0xfffe||u16(16)!=22||u16(14)!=32||u16(18)!=32||u32(24)!=3||u16(12)!=channels*4||u32(8)!=rate*uint64_t(channels)*4)return false;
    constexpr std::array<uint8_t,12> tail{0,0,0x10,0,0x80,0,0,0xaa,0,0x38,0x9b,0x71};
    if(!std::equal(tail.begin(),tail.end(),bytes.begin()+28))return false;
    return bass_layout(rate,channels,u32(20),out);
}
// Separate, same-clock float32 stereo-in/multichannel-out block adapter.
// Host must verify actual endpoint, confirm physical channel map and own storage.
// No device I/O or allocation. Configure/reset only with worker quiescent.
class BassOutput {
    BassManager manager;
    BassLayout layout{};
public:
    bool configure(uint32_t input_rate,const BassLayout& output,const BassManager::Config& config,bool confirmed) noexcept {
        BassLayout checked{};
        if(!confirmed||input_rate!=output.rate||!bass_layout(output.rate,output.channels,output.mask,checked)||checked.slots!=output.slots||config.slots!=std::array<unsigned,3>{0,1,2})return false;
        if(!manager.configure(input_rate,config))return false;
        layout=checked;return true;
    }
    bool reset() noexcept {return manager.reset();}
    std::array<unsigned,3> delay_frames() const noexcept {return manager.delay_frames();}
    struct Stats {double main_min_gain=1,sub_min_gain=1;};
    bool process(std::span<const float> input,std::span<float> output,unsigned frames,bool silent,Stats& stats) noexcept {
        if(!layout.channels||frames>8192||frames>output.size()/layout.channels||(!silent&&frames>input.size()/2))return false;
        const auto count=std::size_t(frames)*layout.channels;
        if(!silent&&frames){
            const auto a=reinterpret_cast<std::uintptr_t>(input.data()),b=reinterpret_cast<std::uintptr_t>(output.data());
            if(a<=b?b-a<std::size_t(frames)*2*sizeof(float):a-b<count*sizeof(float))return false;
        }
        Stats s{};
        for(unsigned f=0;f<frames;++f){
            const auto v=manager.process(silent?0.f:input[f*2],silent?0.f:input[f*2+1]);
            auto* dst=output.data()+std::size_t(f)*layout.channels;
            std::fill_n(dst,layout.channels,0.f);
            for(unsigned c=0;c<3;++c)dst[layout.slots[c]]=v.pcm[c];
            s.main_min_gain=std::min(s.main_min_gain,v.main_gain);s.sub_min_gain=std::min(s.sub_min_gain,v.sub_gain);
        }
        stats=s;return true;
    }
};
}
