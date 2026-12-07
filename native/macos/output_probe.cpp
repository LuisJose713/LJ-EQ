// Read-only Core Audio HAL endpoint probe. No stream, tap or device mutation.
#include <CoreAudio/CoreAudio.h>
#include <CoreFoundation/CoreFoundation.h>
#include <cmath>
#include <iostream>
#include <string>
#include <array>
#include <vector>
#include <cstddef>

namespace {
template<class T> bool get(AudioObjectID object,AudioObjectPropertySelector selector,T& value,
    AudioObjectPropertyScope scope=kAudioObjectPropertyScopeGlobal) noexcept {
    AudioObjectPropertyAddress address{selector,scope,kAudioObjectPropertyElementMain};
    UInt32 size=sizeof(T);
    return AudioObjectGetPropertyData(object,&address,0,nullptr,&size,&value)==noErr&&size==sizeof(T);
}
std::string name(AudioDeviceID device){
    CFStringRef value=nullptr;
    if(!get(device,kAudioObjectPropertyName,value)||!value)return {};
    std::array<char,1024> bytes{};
    const bool ok=CFStringGetCString(value,bytes.data(),bytes.size(),kCFStringEncodingUTF8);
    CFRelease(value);
    return ok?std::string(bytes.data()):std::string{};
}
// Read-only channel capacity. Never infer speaker identity from channel count.
unsigned channel_count(AudioDeviceID device){
    AudioObjectPropertyAddress address{kAudioDevicePropertyStreamConfiguration,kAudioDevicePropertyScopeOutput,kAudioObjectPropertyElementMain};
    UInt32 size=0;
    if(AudioObjectGetPropertyDataSize(device,&address,0,nullptr,&size)!=noErr||
       size<offsetof(AudioBufferList,mBuffers)||size>65536)return 0;
    // max_align_t storage gives suitable alignment for AudioBufferList.
    std::vector<std::max_align_t> memory((size+sizeof(std::max_align_t)-1)/sizeof(std::max_align_t));
    auto* list=reinterpret_cast<AudioBufferList*>(memory.data());
    const UInt32 capacity=size;
    if(AudioObjectGetPropertyData(device,&address,0,nullptr,&size,list)!=noErr||
       size>capacity||size<offsetof(AudioBufferList,mBuffers)||
       list->mNumberBuffers>(size-offsetof(AudioBufferList,mBuffers))/sizeof(AudioBuffer))return 0;
    unsigned channels=0;
    for(UInt32 i=0;i<list->mNumberBuffers;++i){
        const auto n=list->mBuffers[i].mNumberChannels;
        if(n>256-channels)return 0;
        channels+=n;
    }
    return channels;
}
}
int main(){
    AudioDeviceID device=kAudioObjectUnknown;
    if(!get(kAudioObjectSystemObject,kAudioHardwarePropertyDefaultOutputDevice,device)||device==kAudioObjectUnknown){
        std::cout<<"No default output available; no audio changes made.\n";
        return 0; // A headless runner need not provide physical audio.
    }
    Float64 rate=0;UInt32 alive=0,frames=0;
    const bool rate_known=get(device,kAudioDevicePropertyNominalSampleRate,rate)&&std::isfinite(rate)&&rate>0;
    const bool alive_known=get(device,kAudioDevicePropertyDeviceIsAlive,alive);
    const bool frames_known=get(device,kAudioDevicePropertyBufferFrameSize,frames);
    const auto channels=channel_count(device);
    AudioDeviceID current=kAudioObjectUnknown;
    if(!get(kAudioObjectSystemObject,kAudioHardwarePropertyDefaultOutputDevice,current)||current!=device){
        std::cout<<"Output changed during inspection; retry. No audio changes made.\n";return 0;
    }
    const auto label=name(device);
    std::cout<<"Default output: "<<(label.empty()?"(name unavailable)":label)<<"\n";
    if(rate_known)std::cout<<"Nominal sample rate: "<<rate<<" Hz\n";
    if(alive_known)std::cout<<"Device alive: "<<(alive?"yes":"no")<<"\n";
    if(frames_known)std::cout<<"I/O buffer: "<<frames<<" frames\n";
    if(channels){
        std::cout<<"Physical output channel capacity: "<<channels<<"\n";
        constexpr std::array<const char*,6> layouts{"2.0","2.1","2.2","4.0","4.1","4.2"};
        constexpr std::array<unsigned,6> counts{2,3,4,4,5,6};
        std::cout<<"Layouts matching channel count (unconfirmed):";
        bool any=false;
        for(unsigned i=0;i<counts.size();++i)if(channels==counts[i]){std::cout<<" "<<layouts[i];any=true;}
        if(!any)std::cout<<" none";
        std::cout<<"\n";
    }else std::cout<<"Output channel capacity unavailable.\n";
    std::cout<<"Channel capacity is not a speaker map. Confirm physical outputs before routing.\n";
    std::cout<<"Read-only HAL probe; not evidence of active equalization.\n";
}
