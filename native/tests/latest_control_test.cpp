#include <ljeq/control.hpp>
#include <ljeq/direct_effect.hpp>
#include <atomic>
#include <thread>
#include <numbers>
#include <cmath>
#include <iostream>
#include <stdexcept>
using namespace ljeq;
void check(bool b){if(!b)throw std::runtime_error("latest snapshot regression");}
struct Stamp {uint64_t seq=0;std::array<uint64_t,64> values{};};
int main(){
    LatestSnapshot<Stamp> box;
    std::atomic<bool> done=false;
    std::thread producer([&]{
        for(uint64_t i=1;i<=200000;++i){Stamp s;s.seq=i;s.values.fill(i);box.push(s);}
        done.store(true,std::memory_order_release);
    });
    uint64_t last=0;bool valid=true;
    do{Stamp s;if(box.pop(s)){valid&=s.seq>last;for(auto v:s.values)valid&=v==s.seq;last=s.seq;}}while(!done.load(std::memory_order_acquire)||last<200000);
    producer.join();check(valid&&last==200000);
    Stamp empty;check(!box.pop(empty));box.clear();check(!box.pop(empty));
    for(unsigned rate:{44100u,48000u,96000u,192000u}){
        ljeq_settings_v1 flat{};check(ljeq_defaults(&flat,sizeof(flat))==LJEQ_OK);
        flat.bands[3].hz=1000;
        DirectEffect effect;const unsigned frames=rate/100;
        check(effect.lock(rate,2,frames,flat)==LJEQ_OK&&effect.enable_latest_control()==LJEQ_OK);
        auto a=flat,b=flat;
        for(uint64_t seq=1;seq<=10000;++seq){
            a.bands[3].gain_db=seq==10000?-12:double(seq%24)-12;
            b.bands[3].gain_db=seq==10000?6:double(seq%18)-9;
            check(effect.submit_split(LJEQ_EQ_LR,a,b,seq)==LJEQ_OK);
        }
        uint64_t rev=99;check(effect.processed_revision(rev)==LJEQ_OK&&rev==0);
        std::array<float,3840> input{},output{};
        for(unsigned i=0;i<frames;++i)input[2*i]=input[2*i+1]=float(.1*std::sin(2*std::numbers::pi*1000*i/rate));
        for(unsigned block=0;block<60;++block)check(effect.process(std::span(input).first(2*frames),std::span(output).first(2*frames),frames).status==LJEQ_OK);
        check(effect.processed_revision(rev)==LJEQ_OK&&rev==10000);
        double in=0,l=0,r=0;for(unsigned i=0;i<frames;++i){in+=double(input[2*i])*input[2*i];l+=double(output[2*i])*output[2*i];r+=double(output[2*i+1])*output[2*i+1];}
        check(std::abs(10*std::log10(l/in)+12)<.03&&std::abs(10*std::log10(r/in)-6)<.03);
        check(effect.reset()==LJEQ_OK);
        for(uint64_t seq=10001;seq<=10200;++seq)check(effect.submit(flat,seq)==LJEQ_OK);
        for(unsigned block=0;block<60;++block)check(effect.process(std::span(input).first(2*frames),std::span(output).first(2*frames),frames).status==LJEQ_OK);
        check(effect.processed_revision(rev)==LJEQ_OK&&rev==10200);
        // Fully warmed, isolated native DSP: measure PCM frames from a
        // submitted band edit to its completed revision, not wall time or
        // device latency. Preserve 40 ms history and the smooth 20 ms fade.
        auto changed=flat;changed.bands[3].gain_db=-9;
        check(effect.submit(changed,10201)==LJEQ_OK);
        const unsigned small=rate/1000;
        unsigned processed_frames=0;
        do{
            check(effect.process(std::span(input).first(2*small),std::span(output).first(2*small),small).status==LJEQ_OK);
            processed_frames+=small;
            check(effect.processed_revision(rev)==LJEQ_OK);
        }while(rev!=10201&&processed_frames<rate/20);
        // A full history drains at a net three historical frames per live
        // frame; include the complete fade and one block of rounding.
        const unsigned budget=(rate/25+2)/3+rate/50+small;
        check(rev==10201&&processed_frames<=budget);
        std::cout<<"Native isolated band edit "<<rate<<" Hz: "<<processed_frames
                 <<" PCM frames to completed revision ("<<1000.0*processed_frames/rate<<" ms of PCM)\n";
    }
    std::cout<<"OK: coherent concurrent mailbox, 10000 edits per rate, split PCM and reset retention\n";
}
