#include <ljeq/adaptive_bass.hpp>
#include <ljeq/cable_playback.hpp>
#include <ljeq/night_mode.hpp>
#include <array>
#include <cmath>
#include <iostream>
#include <numbers>
#include <stdexcept>
#include <string>

namespace {
using namespace ljeq;
#define REQUIRE(condition) do { if(!(condition))throw std::runtime_error(#condition); } while(false)
AdvancedProfile flat(){
    AdvancedProfile p{};
    REQUIRE(ljeq_defaults(&p.first,sizeof(p.first))==LJEQ_OK);
    p.second=p.first;
    return p;
}
void profiles(unsigned rate){
    auto p=flat();
    p.first.bands[1].gain_db=8;p.first.preamp_db=-9;
    p.dynamic[0]=default_dynamic_band();
    REQUIRE(set_night(p.dynamic,rate,2));
    const auto initial=AdvancedProfileCodec::encode_for_storage(p,rate);
    REQUIRE(!initial.empty()&&!adaptive_bass_level(p.dynamic));
    REQUIRE(!set_adaptive_bass(p.dynamic,rate,4)&&!set_adaptive_bass(p.dynamic,0,2));
    for(unsigned level:{1u,3u,2u}){
        REQUIRE(set_adaptive_bass(p.dynamic,rate,level)&&set_adaptive_bass(p.dynamic,rate,level));
        AdvancedProfile restored{};
        REQUIRE(AdvancedProfileCodec::decode(AdvancedProfileCodec::encode_for_storage(p,rate),rate,restored));
        REQUIRE(adaptive_bass_level(restored.dynamic)==level&&night_level(restored.dynamic)==2);
        p=restored;
    }
    auto edited=p;
    edited.dynamic[adaptive_bass_start+1].threshold_db=-21;
    const auto custom=AdvancedProfileCodec::encode(edited,rate);
    REQUIRE(!adaptive_bass_level(edited.dynamic)&&!set_adaptive_bass(edited.dynamic,rate,3));
    REQUIRE(set_adaptive_bass(edited.dynamic,rate,0)&&AdvancedProfileCodec::encode(edited,rate)==custom);
    REQUIRE(set_adaptive_bass(p.dynamic,rate,0)&&AdvancedProfileCodec::encode_for_storage(p,rate)==initial);
    p.dynamic[adaptive_bass_start+1]=default_dynamic_band();
    REQUIRE(!set_adaptive_bass(p.dynamic,rate,1)&&!p.dynamic[adaptive_bass_start].struct_size);
}

// Coherent projections separate the low tone from three simultaneous
// midrange tones. The 1 s window contains whole cycles at every test rate.
struct Measurement {
    double attack=0;
    std::array<double,4> db{};
};
Measurement measure(unsigned rate,unsigned level,double bass,double amplitude){
    auto p=flat();
    REQUIRE(set_adaptive_bass(p.dynamic,rate,level));
    CablePlayback player;
    REQUIRE(player.start(rate,2,p)&&player.attenuation_db()==0);
    uint32_t latency=1;
    REQUIRE(ljeq_latency_frames(player.get(),&latency)==LJEQ_OK&&latency==0);
    const std::array<double,4> hz{bass,250.,1000.,3500.},amps{amplitude,.075,.065,.035};
    const auto block=rate/100;
    std::array<float,3840> pcm{};
    std::array<double,4> sine{},cosine{};
    double onset_in=0,onset_out=0;
    for(unsigned n=0;n<150;++n){
        for(unsigned i=0;i<block;++i){
            const double phase=2*std::numbers::pi*(n*block+i)/rate;
            double x=0;
            for(unsigned k=0;k<hz.size();++k)x+=amps[k]*std::sin(hz[k]*phase);
            pcm[2*i]=float(x);pcm[2*i+1]=-.5f*pcm[2*i];
            if(!n)onset_in+=x*x;
        }
        REQUIRE(ljeq_process(player.get(),pcm.data(),block)==LJEQ_OK);
        for(unsigned i=0;i<block;++i){
            const double y=pcm[2*i];
            REQUIRE(std::isfinite(y)&&std::abs(y)<.892&&std::abs(y*.5+pcm[2*i+1])<1.e-6);
            if(!n)onset_out+=y*y;
            if(n<50)continue;
            const double phase=2*std::numbers::pi*(n*block+i)/rate;
            for(unsigned k=0;k<hz.size();++k){
                sine[k]+=y*std::sin(hz[k]*phase);cosine[k]+=y*std::cos(hz[k]*phase);
            }
        }
    }
    ljeq_meter_v2 meter{};
    REQUIRE(ljeq_meter_read_v2(player.get(),&meter,sizeof(meter))==LJEQ_OK);
    REQUIRE(!meter.audio.clip_blocks&&meter.limiter_min_gain>.9999);
    Measurement m{};m.attack=10*std::log10(onset_out/onset_in);
    for(unsigned i=0;i<hz.size();++i)m.db[i]=20*std::log10(2*std::hypot(sine[i],cosine[i])/(rate*amps[i]));
    return m;
}
void live_edits(unsigned rate){
    auto p=flat();CablePlayback player;
    REQUIRE(player.start(rate,2,p));
    const unsigned block=rate/100;
    std::array<float,3840> samples{};
    double in=0,out=0;
    for(unsigned n=0;n<360;++n){
        if(n==10||n==40||n==80||n==330){
            const unsigned level=n==10?1:n==40?3:n==80?2:0;
            REQUIRE(set_adaptive_bass(p.dynamic,rate,level)&&player.update(p));
        }
        const double amp=n<100||n>=330?.64:.045;
        for(unsigned i=0;i<block;++i){
            const auto v=float(amp*std::sin(2*std::numbers::pi*50*(n*block+i)/rate));
            samples[2*i]=v;samples[2*i+1]=0;
            if(n>=300&&n<330)in+=double(v)*v;
        }
        REQUIRE(ljeq_process(player.get(),samples.data(),block)==LJEQ_OK);
        if(n==20||n==50||n==90||n==340)REQUIRE(player.processed()==player.requested());
        for(unsigned i=0;i<block;++i){
            REQUIRE(samples[2*i+1]==0&&std::isfinite(samples[2*i]));
            if(n>=300&&n<330)out+=double(samples[2*i])*samples[2*i];
            if(n>=340)REQUIRE(samples[2*i]==float(amp*std::sin(2*std::numbers::pi*50*(n*block+i)/rate)));
        }
    }
    REQUIRE(std::abs(10*std::log10(out/in))<.005);
}
}
int main(){
    try{
        for(unsigned rate:{44100u,48000u,88200u,96000u,176400u,192000u}){
            profiles(rate);live_edits(rate);
            for(double hz:{42.,85.}){
                const auto soft=measure(rate,3,hz,.08);
                for(double db:soft.db)REQUIRE(std::abs(db)<.001);
                double prior=0;
                for(unsigned level:{1u,2u,3u}){
                    const auto m=measure(rate,level,hz,.65);
                    std::cout<<rate<<" Hz, "<<hz<<" Hz, level "<<level<<", first 10 ms "<<m.attack
                             <<", steady bass "<<m.db[0]<<", 250/1000/3500 Hz "<<m.db[1]<<" "<<m.db[2]<<" "<<m.db[3]<<'\n';
                    REQUIRE(std::abs(m.attack)<.03&&m.db[0]<prior-.7&&m.db[0]>-5.5);
                    REQUIRE(std::abs(m.db[1])<.35&&std::abs(m.db[2])<.025&&std::abs(m.db[3])<.005);
                    prior=m.db[0];
                }
            }
        }
    }catch(const std::exception& e){std::cerr<<e.what()<<'\n';return 1;}
}
