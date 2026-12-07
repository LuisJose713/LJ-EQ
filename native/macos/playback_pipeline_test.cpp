#include "playback_pipeline.hpp"
#include <array>
#include <cmath>
#include <iostream>
#include <stdexcept>
using namespace ljeq::macos;
void check(bool ok){if(!ok)throw std::runtime_error("macOS playback pipeline regression");}
int main(){
    using Pipeline=PlaybackPipeline<2,1024,64,128>;
    ljeq_settings_v1 flat{};
    check(ljeq_defaults(&flat,sizeof(flat))==LJEQ_OK);
    Pipeline route;
    std::array<float,128> source{},dest{};
    source.fill(.1f);dest.fill(1);
    check(!route.render(dest,64));for(float v:dest)check(v==0);
    check(route.prepare(48000,flat)==LJEQ_OK);
    check(!route.render(dest,64)&&!route.ready());
    check(route.capture(source,64)&&route.ready());
    check(route.render(dest,64)&&dest==source);
    auto left=flat,right=flat;left.preamp_db=-6;right.preamp_db=-12;
    check(route.submit_split(LJEQ_EQ_LR,left,right,1)==LJEQ_OK);
    for(int i=0;i<300;++i)check(route.capture(source,64)&&route.render(dest,64));
    for(unsigned i=0;i<dest.size();++i)
        check(std::abs(dest[i]-.1*std::pow(10.,i%2?-.6:-.3))<.0001);
    uint64_t rev=0;check(route.processed_revision(rev)==LJEQ_OK&&rev==1);
    // Confirm latest revision survives rapid UI updates.
    for(uint64_t i=2;i<=502;++i){
        left.preamp_db=i==502?-9:-3;
        check(route.submit_split(LJEQ_EQ_LR,left,right,i)==LJEQ_OK);
    }
    for(int i=0;i<300;++i)check(route.capture(source,64)&&route.render(dest,64));
    check(route.processed_revision(rev)==LJEQ_OK&&rev==502);
    for(unsigned i=0;i<dest.size();++i)
        check(std::abs(dest[i]-.1*std::pow(10.,i%2?-.6:-.45))<.0001);
    // Device loss cannot replay stale processed samples.
    check(route.capture(source,64));route.device_lost();dest.fill(1);
    check(!route.render(dest,64)&&route.fault()==RenderFault::device_lost);
    for(float v:dest)check(v==0);
    check(!route.capture(source,64)&&route.submit(flat,503)==LJEQ_INVALID);
    Pipeline bad;check(bad.prepare(48000,flat)==LJEQ_OK);
    check(!bad.capture(std::span(source).first(1),64)&&bad.fault()==RenderFault::invalid_buffer);
    Pipeline underrun;check(underrun.prepare(48000,flat)==LJEQ_OK);
    check(underrun.capture(source,64)&&underrun.render(dest,64));
    check(!underrun.render(dest,64)&&underrun.fault()==RenderFault::underrun);
    for(float v:dest)check(v==0);
    PlaybackPipeline<1,1024,64,128> mono;
    check(mono.prepare(44100,flat)==LJEQ_OK);
    check(mono.submit_split(LJEQ_EQ_LR,left,right,1)==LJEQ_INVALID);
    check(mono.capture({},64,true)&&mono.render(std::span(dest).first(64),64));
    for(unsigned i=0;i<64;++i)check(dest[i]==0);
    std::cout<<"OK: capture-DSP-render pipeline, latest revision, split stereo, mono, fail-safe faults\n";
}
