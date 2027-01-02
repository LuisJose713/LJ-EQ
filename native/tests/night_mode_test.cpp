#include <ljeq/cable_playback.hpp>
#include <ljeq/tone_controls.hpp>
#include <ljeq/night_mode.hpp>
#include <ljeq/direct_effect.hpp>
#include <iostream>
#include <stdexcept>
using namespace ljeq;
void check(bool ok){if(!ok)throw std::runtime_error("night mode regression");}
double transfer(const AdvancedProfile& p,unsigned rate,double hz,double amp){
    DirectEffect effect;
    check(effect.lock(rate,2,256,p.first)==LJEQ_OK);
    for(unsigned i=0;i<p.dynamic.size();++i)if(p.dynamic[i].struct_size)
        check(effect.configure_dynamic_band(i,p.dynamic[i])==LJEQ_OK);
    double input=0,output=0;
    for(unsigned t=0;t<rate/3;t+=256){
        float in[512]{},out[512]{};
        for(unsigned i=0;i<256;++i){
            in[2*i]=float(amp*std::sin(2*std::numbers::pi*hz*(t+i)/rate));
            in[2*i+1]=-.5f*in[2*i];
        }
        check(effect.process(in,out,256).status==LJEQ_OK);
        if(t<rate/6)continue;
        for(unsigned i=0;i<512;i+=2){
            check(std::abs(out[i+1]+.5f*out[i])<1e-6);
            input+=in[i]*in[i];output+=out[i]*out[i];
        }
    }
    return 10*std::log10(output/input);
}
int main(){
    for(unsigned fs:{44100u,48000u,96000u,192000u}){
        AdvancedProfile p{};
        check(ljeq_defaults(&p.first,sizeof(p.first))==LJEQ_OK);
        p.dynamic[0]=default_dynamic_band();
        const auto original=AdvancedProfileCodec::encode(p,fs);
        check(!original.empty()&&!set_night(p.dynamic,fs,4)&&!set_night(p.dynamic,0,1));
        for(double hz:{75.,350.,1800.,7400.}){
            double previous=0;
            for(unsigned level=1;level<=3;++level){
                check(set_night(p.dynamic,fs,level)&&set_night(p.dynamic,fs,level));
                AdvancedProfile saved{};
                check(AdvancedProfileCodec::decode(AdvancedProfileCodec::encode(p,fs),fs,saved));
                check(night_level(saved.dynamic)==level);
                check(std::abs(transfer(saved,fs,hz,.005))<.01);
                double db=transfer(saved,fs,hz,.5);
                check(db<previous-1.);previous=db;
                if(fs==48000)std::cout<<hz<<" Hz level "<<level<<" "<<db<<" dB\n";
            }
            check(set_night(p.dynamic,fs,0)&&AdvancedProfileCodec::encode(p,fs)==original);
        }
        auto combined=p;
        check(render_tone(p.first,fs,{45,35},combined.first)==ToneResult::ok);
        combined.first.width=120;
        CablePlayback cable;
        check(cable.start(fs,2,combined));
        for(unsigned level:{1u,3u,0u}){
            check(set_night(combined.dynamic,fs,level)&&cable.update(combined));
            for(unsigned n=0;n<fs/256;++n){
                float samples[512]{};
                check(ljeq_process(cable.get(),samples,256)==LJEQ_OK);
            }
            check(cable.requested()==cable.processed());
        }
        check(set_night(p.dynamic,fs,2));
        p.dynamic.back().enabled=0;
        auto custom=AdvancedProfileCodec::encode(p,fs);
        check(!night_level(p.dynamic)&&!set_night(p.dynamic,fs,3));
        check(set_night(p.dynamic,fs,0)&&AdvancedProfileCodec::encode(p,fs)==custom);
    }
}
