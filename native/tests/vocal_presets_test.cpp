#include <ljeq/vocal_presets.hpp>
#include <ljeq/direct_effect.hpp>
#include <ljeq/system_profile.hpp>
#include <iostream>
#include <cmath>
#include <numbers>
#include <stdexcept>
using namespace ljeq;
void check(bool b){if(!b)throw std::runtime_error("vocal profile regression");}
int main(){
    for(unsigned fs:{44100u,48000u,96000u,192000u})for(unsigned count=5;count<=16;++count){
        ljeq_settings_v1 flat{};check(ljeq_defaults(&flat,sizeof(flat))==LJEQ_OK);
        EditorModel model;check(model.bind(fs,flat)&&model.new_flat_layout(count));
        auto reference=model.draft();reference.bands[0].gain_db=12;reference.bypass=1;reference.mode=LJEQ_MONO;
        for(auto mode:{VocalFocus::reduce_center,VocalFocus::focus_center}){
            AdvancedProfile p{};check(vocal_preset(reference,fs,count-1,mode,p)&&p.domain==LJEQ_EQ_MS);
            check(p.active==(mode==VocalFocus::reduce_center?1u:0u)&&p.first.count==count&&p.second.count==count);
            for(unsigned i=0;i<count;++i)check(p.first.bands[i].hz==reference.bands[i].hz&&p.first.bands[i].gain_db==0&&p.second.bands[i].gain_db==0);
            const auto raw=AdvancedProfileCodec::encode(p,fs);AdvancedProfile restored{};
            check(AdvancedProfileCodec::decode(raw,fs,restored));
            DirectEffect effect;check(effect.lock_split(fs,32,restored.domain,restored.first,restored.second)==LJEQ_OK);
            const double atten=std::pow(10.,-24./20.);
            const float in[]={.2f,.2f,.2f,-.2f},out_expected[]={float(.2*(mode==VocalFocus::reduce_center?atten:1)),float(.2*(mode==VocalFocus::reduce_center?atten:1)),float(.2*(mode==VocalFocus::focus_center?atten:1)),float(-.2*(mode==VocalFocus::focus_center?atten:1))};
            float out[4]{};check(effect.process(in,out,2).status==LJEQ_OK);
            for(unsigned i=0;i<4;++i)check(std::abs(out[i]-out_expected[i])<1e-6);
            const auto apo=system_profile(p,fs,2,"{99887766-5544-3322-1100-AABBCCDDEEFF}");
            check(apo.find("Preamp: -24.000000000000 dB")!=apo.npos);
        }
    }
    // New profiles use the same actual DSP and codec as the original presets.
    for(unsigned fs:{44100u,48000u,96000u,192000u})for(unsigned count=5;count<=16;++count){
        ljeq_settings_v1 flat{};check(ljeq_defaults(&flat,sizeof(flat))==LJEQ_OK);
        EditorModel model;check(model.bind(fs,flat)&&model.new_flat_layout(count));
        auto reference=model.draft();reference.preamp_db=-2;
        for(bool focus:{false,true}){
            AdvancedProfile p{};
            check(vocal_preset(reference,fs,count-1,focus?VocalFocus::focus_natural:VocalFocus::reduce_natural,p));
            check(p.domain==LJEQ_EQ_MS&&p.active==(focus?0u:1u));
            check(p.first.count==count&&p.second.count==count&&p.first.preamp_db==-2&&p.second.preamp_db==-2);
            const auto shape=natural_vocal_shape(focus);
            const auto& cut=focus?p.second:p.first;
            const auto& keep=focus?p.first:p.second;
            unsigned changed=0;
            for(unsigned i=0;i<count;++i){
                check(keep.bands[i].gain_db==0);
                if(cut.bands[i].gain_db!=0){
                    ++changed;check(cut.bands[i].hz==shape.hz&&cut.bands[i].gain_db==shape.gain_db&&cut.bands[i].q==shape.q&&cut.bands[i].kind==LJEQ_BELL);
                }
            }
            check(changed==1);
            AdvancedProfile restored{};
            check(AdvancedProfileCodec::decode(AdvancedProfileCodec::encode(p,fs),fs,restored));
            check(!system_profile(restored,fs,2,"{99887766-5544-3322-1100-AABBCCDDEEFF}").empty());
            if(count!=16)continue;
            for(bool side:{false,true})for(double hz:{80.,1600.,12000.}){
                DirectEffect effect;check(effect.lock_split(fs,32,restored.domain,restored.first,restored.second)==LJEQ_OK);
                double input_energy=0,output_energy=0;
                for(unsigned start=0;start<fs/5;start+=32){
                    const auto frames=std::min(32u,fs/5-start);
                    float in[64]{},out[64]{};
                    for(unsigned i=0;i<frames;++i){
                        const auto sample=float(.1*std::sin(2*std::numbers::pi*hz*(start+i)/fs));
                        in[2*i]=sample;in[2*i+1]=side?-sample:sample;
                    }
                    check(effect.process(in,out,frames).status==LJEQ_OK);
                    for(unsigned i=0;i<frames;++i)if(start+i>=fs/10){
                        input_energy+=double(in[2*i])*in[2*i];
                        output_energy+=double(out[2*i])*out[2*i];
                    }
                }
                const auto gain_db=10*std::log10(output_energy/input_energy)+2;
                const bool attenuated=side==focus;
                if(attenuated&&hz==1600.)check(std::abs(gain_db-shape.gain_db)<.05);
                else check(std::abs(gain_db)<.5);
            }
        }
    }
    std::cout<<"OK: 96 original and 96 natural vocal-focus profiles, PCM response, persistence and APO export\n";
}
