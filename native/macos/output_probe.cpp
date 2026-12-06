// Read-only Core Audio HAL endpoint probe. No stream, tap or device mutation.
#include <CoreAudio/CoreAudio.h>
#include <CoreFoundation/CoreFoundation.h>
#include <cmath>
#include <iostream>
#include <string>
#include <array>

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
    AudioDeviceID current=kAudioObjectUnknown;
    if(!get(kAudioObjectSystemObject,kAudioHardwarePropertyDefaultOutputDevice,current)||current!=device){
        std::cout<<"Output changed during inspection; retry. No audio changes made.\n";return 0;
    }
    const auto label=name(device);
    std::cout<<"Default output: "<<(label.empty()?"(name unavailable)":label)<<"\n";
    if(rate_known)std::cout<<"Nominal sample rate: "<<rate<<" Hz\n";
    if(alive_known)std::cout<<"Device alive: "<<(alive?"yes":"no")<<"\n";
    if(frames_known)std::cout<<"I/O buffer: "<<frames<<" frames\n";
    std::cout<<"Read-only HAL probe; not evidence of active equalization.\n";
}
