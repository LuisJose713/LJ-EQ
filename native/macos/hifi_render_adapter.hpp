#pragma once
#include <ljeq/hifi_multichannel.hpp>
#include <memory>
namespace ljeq::macos {
// A host-supplied mapping must be confirmed for the currently inspected
// device and clock. A stored EQ profile alone never authorizes playback.
// Slots refer to the order of the physical PCM output channels, not labels.
struct HiFiOutputPlan {
    unsigned rate=0,physical_channels=0;
    std::array<unsigned,6> slots{255,255,255,255,255,255};
    bool confirmed=false;
    bool apply(const hifi::Config& profile,hifi::Config& out) const noexcept {
        const unsigned mode=static_cast<unsigned>(profile.mode);
        if(!confirmed||mode>=hifi::layouts.size()||rate<44100||rate>192000||
           physical_channels<2||physical_channels>6)return false;
        const auto [mains,subs]=hifi::layouts[mode];
        if(physical_channels!=mains+subs)return false;
        auto next=profile;next.outputs=physical_channels;
        unsigned used=0;
        for(unsigned role=0;role<6;++role){
            const bool active=role<mains||(role>=hifi::sub1&&role<hifi::sub1+subs);
            const auto slot=slots[role];
            if(!active){if(slot!=hifi::unused)return false;next.channels[role].slot=hifi::unused;continue;}
            if(slot>=physical_channels||(used&(1u<<slot)))return false;
            used|=1u<<slot;next.channels[role].slot=slot;
        }
        out=next;return true;
    }
};
// Portable PCM host boundary. Prepare off callback, process with separate
// bounded buffers. A real HAL host must independently confirm the topology.
class HiFiRenderAdapter {
    std::unique_ptr<hifi::Engine> engine;
    unsigned channels_=0;
    std::atomic<bool> fault_{false};
public:
    bool prepare(const hifi::Config& profile,const HiFiOutputPlan& plan){
        if(engine)return false;
        hifi::Config mapped{};if(!plan.apply(profile,mapped))return false;
        try{
            auto next=std::make_unique<hifi::Engine>();
            if(!next->configure(plan.rate,mapped,true))return false;
            channels_=mapped.outputs;engine=std::move(next);fault_.store(false,std::memory_order_release);return true;
        }catch(...){return false;}
    }
    unsigned channels()const noexcept{return channels_;}
    bool process(std::span<const float> input,std::span<float> output,unsigned frames)noexcept{
        if(!engine||fault_.load(std::memory_order_acquire)||frames>8192||input.size()!=std::size_t(frames)*2||
           output.size()!=std::size_t(frames)*channels_||
           !engine->process(input,output,frames)){
            std::fill(output.begin(),output.end(),0.f);fault_.store(true,std::memory_order_release);return false;
        }
        return true;
    }
    bool submit_eq(const hifi::EqSettings& eq,std::uint64_t revision)noexcept{
        return engine&&!fault_.load(std::memory_order_acquire)&&engine->submit_eq(eq,revision);
    }
    std::uint64_t processed_revision()const noexcept{return engine?engine->processed_revision():0;}
    bool read_meter(hifi::MeterReading& out)const noexcept{return engine&&engine->read_meter(out);}
};
}
