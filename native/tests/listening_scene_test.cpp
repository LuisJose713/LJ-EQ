#include <ljeq/listening_scene.hpp>
#include <ljeq/direct_effect.hpp>
#include <ljeq/system_profile.hpp>
#include <cmath>
#include <iostream>
#include <numbers>
#include <stdexcept>
using namespace ljeq;
void check(bool yes){if(!yes)throw std::runtime_error("listening scene regression");}
// Correlated input isolates Mid. Opposite-polarity input isolates Side.
double transfer(const AdvancedProfile& p,unsigned fs,bool side,double hz){
    DirectEffect effect;
    check(effect.lock_split(fs,64,p.domain,p.first,p.second)==LJEQ_OK);
    double input=0,output=0;
    for(unsigned offset=0;offset<fs/5;offset+=64){
        float in[128]{},out[128]{};
        for(unsigned i=0;i<64;++i){
            in[2*i]=float(.03*std::sin(2*std::numbers::pi*hz*(i+offset)/fs));
            in[2*i+1]=side?-in[2*i]:in[2*i];
        }
        check(effect.process(in,out,64).status==LJEQ_OK);
        if(offset<fs/10)continue;
        for(unsigned i=0;i<128;i+=2){
            check(std::abs(out[i]-(side?-out[i+1]:out[i+1]))<1.e-5);
            input+=in[i]*in[i];output+=out[i]*out[i];
        }
    }
    return 10*std::log10(output/input);
}
int main(){
    ljeq_settings_v1 s{};check(ljeq_defaults(&s,sizeof(s))==LJEQ_OK);
    AdvancedProfile source{},result{};
    unsigned cases=0,pcm=0;
    for(unsigned count:{5u,8u,12u,16u}){
        const auto fs=count==5?44100u:count==8?48000u:count==12?96000u:192000u;
        EditorModel editor;check(editor.bind(fs,s)&&editor.new_flat_layout(count));
        source.first=source.second=editor.draft();
        for(unsigned scene=0;scene<listening_scenes.size();++scene)for(unsigned level=0;level<3;++level){
            check(listening_scene(source,fs,scene,level,result));
            check(result.domain==LJEQ_EQ_MS&&result.first.count==count&&result.second.count==count);
            check(result.first.preamp_db==result.second.preamp_db&&result.first.preamp_db<=-1.);
            check(result.first_selected<count&&result.second_selected<count);
            const auto encoded=AdvancedProfileCodec::encode(result,fs);
            AdvancedProfile saved{};
            check(AdvancedProfileCodec::decode(encoded,fs,saved));
            const auto config=system_profile(saved,fs,2,"{99887766-5544-3322-1100-AABBCCDDEEFF}");
            check(config.find("Copy: L=L+R R=L+-1.0*R")!=std::string::npos);
            const auto& shape=listening_scenes[scene];
            check(result.first.bands[result.first_selected].hz==scene_hz[shape.focus]);
            for(bool side:{false,true}){
                const auto& channel=side?saved.second:saved.first;
                check(editor.bind(fs,channel));
                std::array<double,3001> response{};
                check(editor.curve(response)&&*std::max_element(response.begin(),response.end())<=-.999);
                if(count!=8||level!=2)continue;
                for(double hz:{40.,1000.,10000.}){
                    const auto i=std::size_t(std::lround(1000*std::log10(hz/20.)));
                    const auto measured=transfer(saved,fs,side,hz);
                    check(std::abs(measured-response[i])<.06);
                    if(scene==0&&hz==40.)check(side?measured<-4.:measured>-2.);
                    if(scene==3&&side)check(hz==40.?measured<-4.:measured>channel.preamp_db);
                    ++pcm;
                }
            }
            ++cases;
        }
    }
    source.first.preamp_db=-11;
    check(listening_scene(source,48000,0,2,result)&&result.first.preamp_db==-11);
    auto same=result;check(listening_scene(result,48000,0,2,same));
    check(AdvancedProfileCodec::encode(same,48000)==AdvancedProfileCodec::encode(result,48000));
    result.active=99;
    check(!listening_scene(source,48000,4,0,result)&&!listening_scene(source,48000,1,3,result));
    source.first.bypass=1;check(!listening_scene(source,48000,0,1,result));
    source.first.bypass=0;source.first.balance=1;check(!listening_scene(source,48000,0,1,result));
    source.first.balance=0;source.domain=LJEQ_EQ_LR;check(!listening_scene(source,48000,0,1,result));
    source.domain=0;source.dynamic[0]=default_dynamic_band();source.dynamic[0].enabled=1;
    check(!listening_scene(source,48000,0,1,result)&&result.active==99);
    std::cout<<"OK: "<<cases<<" profile round trips, independent channel headroom and "<<pcm<<" PCM comparisons\n";
}
