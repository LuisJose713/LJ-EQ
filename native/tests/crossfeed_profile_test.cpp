#include <ljeq/crossfeed_profile.hpp>
#include <ljeq/direct_effect.hpp>
#include <ljeq/system_profile.hpp>
#include <cmath>
#include <numbers>
#include <iostream>
#include <stdexcept>
using namespace ljeq;
void check(bool b){if(!b)throw std::runtime_error("crossfeed profile regression");}
double measure(DirectEffect& effect,unsigned fs,double hz,bool side){
    double input=0,output=0;
    for(unsigned start=0;start<fs/5;start+=32){
        const auto frames=std::min(32u,fs/5-start);
        float in[64]{},out[64]{};
        for(unsigned i=0;i<frames;++i){
            const auto sample=float(.05*std::sin(2*std::numbers::pi*hz*(start+i)/fs));
            in[2*i]=sample;in[2*i+1]=side?-sample:sample;
        }
        check(effect.process(in,out,frames).status==LJEQ_OK);
        for(unsigned i=0;i<frames;++i)if(start+i>=fs/10){
            input+=double(in[2*i])*in[2*i];output+=double(out[2*i])*out[2*i];
        }
    }
    return 10*std::log10(output/input);
}
int main(){
    unsigned profiles=0,pcm=0;
    for(unsigned fs:{44100u,48000u,96000u,192000u})for(unsigned count=5;count<=LJEQ_MAX_BANDS;++count){
        ljeq_settings_v1 initial{};check(ljeq_defaults(&initial,sizeof(initial))==LJEQ_OK);
        EditorModel model;check(model.bind(fs,initial)&&model.new_flat_layout(count));
        AdvancedProfile source{};source.first=source.second=model.draft();
        source.first.preamp_db=-4;source.first.bands[0].gain_db=2;
        for(unsigned level=1;level<=3;++level){
            AdvancedProfile p{};
            check(crossfeed_profile(source,fs,count-1,level,p));
            check(p.domain==LJEQ_EQ_MS&&p.active==1&&p.first_selected==count-1);
            check(p.first.count==count&&p.first.preamp_db==-4&&p.second.preamp_db==-4);
            check(p.second.count==std::min(LJEQ_MAX_BANDS,count+1));
            check(ProfileCodec::encode(p.first,p.first_selected,fs)==ProfileCodec::encode(source.first,count-1,fs));
            const auto& slot=p.second.bands[p.second_selected];
            check(slot.kind==LJEQ_LOW&&slot.hz==700&&slot.gain_db==-3.*level);
            AdvancedProfile restored{};
            check(AdvancedProfileCodec::decode(AdvancedProfileCodec::encode(p,fs),fs,restored));
            check(!system_profile(restored,fs,2,"{99887766-5544-3322-1100-AABBCCDDEEFF}").empty());
            ++profiles;
            if(count!=16&&count!=LJEQ_MAX_BANDS)continue;
            for(bool side:{false,true})for(double hz:{40.,12000.}){
                DirectEffect reference,effect;
                check(reference.lock(fs,2,32,source.first)==LJEQ_OK);
                check(effect.lock_split(fs,32,restored.domain,restored.first,restored.second)==LJEQ_OK);
                const double change=measure(effect,fs,hz,side)-measure(reference,fs,hz,side);
                if(side&&hz==40.)check(std::abs(change+3.*level)<.1);
                else check(std::abs(change)<.1);
                ++pcm;
            }
        }
        AdvancedProfile untouched{};untouched.active=99;
        check(!crossfeed_profile(source,fs,count-1,0,untouched)&&untouched.active==99);
        source.first.bypass=1;check(!crossfeed_profile(source,fs,0,1,untouched)&&untouched.active==99);
        source.first.bypass=0;source.dynamic[0]=default_dynamic_band();
        check(!crossfeed_profile(source,fs,0,1,untouched)&&untouched.active==99);
    }
    std::cout<<"OK: "<<profiles<<" crossfeed profiles, "<<pcm<<" PCM comparisons, profile persistence and APO export\n";
}
