#include "hifi_render_adapter.hpp"
#include <iostream>
#include <stdexcept>
using namespace ljeq;
using namespace ljeq::hifi;
using namespace ljeq::macos;
void check(bool ok){if(!ok)throw std::runtime_error("Hi-Fi host adapter regression");}
int main(){
    for(unsigned rate:{44100u,48000u,88200u,96000u,176400u,192000u})for(unsigned m=0;m<6;++m){
        auto config=defaults(static_cast<Mode>(m));
        HiFiOutputPlan plan{};plan.rate=rate;plan.physical_channels=config.outputs;
        for(unsigned i=0;i<6;++i)if(config.channels[i].slot!=unused)
            plan.slots[i]=config.outputs-1-config.channels[i].slot;
        Config mapped{};check(!plan.apply(config,mapped));
        plan.confirmed=true;check(plan.apply(config,mapped));
        auto invalid=plan;invalid.slots[front_r]=invalid.slots[front_l];check(!invalid.apply(config,mapped));
        invalid=plan;++invalid.physical_channels;check(!invalid.apply(config,mapped));
        HiFiRenderAdapter adapter;check(adapter.prepare(config,plan)&&adapter.channels()==config.outputs);
        std::array<float,128> input{};std::array<float,384> output{};
        for(unsigned i=0;i<64;++i){input[2*i]=.2f;input[2*i+1]=.05f;}
        auto dst=std::span(output).first(64*config.outputs);
        for(unsigned i=0;i<rate/64;++i)check(adapter.process(input,dst,64));
        for(float x:dst)check(std::isfinite(x)&&std::abs(x)<=.892f);
        if(layouts[m][1]==0){check(std::abs(dst[plan.slots[front_l]]-.2f)<.0001f&&std::abs(dst[plan.slots[front_r]]-.05f)<.0001f);}
        else{check(std::abs(dst[plan.slots[sub1]]-.125*std::pow(10.,-.3))<.001);}
        MeterReading reading{};check(adapter.read_meter(reading)&&reading.outputs==config.outputs);
        check(!adapter.process(input,dst.first(dst.size()-1),64));
        check(!adapter.process(input,dst,64)&&std::all_of(dst.begin(),dst.end(),[](float x){return x==0;}));
    }
    std::cout<<"OK: 36 Hi-Fi format/layout combinations, explicit slot mapping and fail-closed PCM\n";
}
