#include <ljeq/listening_mode.hpp>
#include <ljeq/app_modes.hpp>
#include <ljeq/direct_effect.hpp>
#include <cmath>
#include <iostream>
#include <numbers>
#include <stdexcept>
using namespace ljeq;

void check(bool ok,const char* why){if(!ok)throw std::runtime_error(why);}

// Send a sine into only one channel and measure settled gain in the actual DSP.
double measure(const ljeq_settings_v1& s,unsigned rate,double hz,unsigned channel){
    DirectEffect effect;
    check(effect.lock(rate,2,128,s)==LJEQ_OK,"lock mode");
    double input=0,output=0;
    for(unsigned offset=0;offset<rate/4;offset+=128){
        float in[256]{},out[256]{};
        for(unsigned i=0;i<128;++i)
            in[2*i+channel]=float(.03*std::sin(2*std::numbers::pi*hz*(i+offset)/rate));
        check(effect.process(in,out,128).status==LJEQ_OK,"render mode");
        if(offset<rate/8)continue;
        for(unsigned i=channel;i<256;i+=2){
            check(std::abs(out[i^1])<1.e-6,"no bleed between channels");
            input+=in[i]*in[i];output+=out[i]*out[i];
        }
    }
    return 10*std::log10(output/input);
}
void test_app_modes(){
    AppModes rules;
    check(rules.assign("Game.EXE",1)&&rules.assign("video player.exe",2),"assign by basename");
    check(rules.find("GAME.exe")==1&&rules.find("player.exe")==AppModes::idle,"exact executable");
    check(!rules.assign("../Game.exe",0)&&!rules.assign("x.exe\n",1)&&!rules.assign("x.exe",4),"reject invalid mapping");
    AppModes copy;
    check(copy.decode(rules.encode())&&copy.encode()==rules.encode(),"read back");
    check(!copy.decode(rules.encode()+"2\tGAME.EXE\n")&&copy.find("game.exe")==1,"atomic parse");
    check(!copy.decode(rules.encode()+"2\ttruncated.exe"),"reject truncated lines");
    check(rules.assign("game.exe",0)&&rules.rules.size()==2&&rules.find("game.exe")==0,"reassign");
    check(AppModes::merge(1,2)==AppModes::uncertain&&AppModes::merge(1,1)==1,"no guessing between modes");
    AppModeGate gate;
    check(!gate.observe(1,0,0)&&!gate.observe(1,1000,0)&&gate.observe(1,2000,0)==1,"wait for playback");
    gate.manual(1);
    check(!gate.observe(1,4000,3)&&!gate.observe(1,5000,3),"manual choice wins");
    check(!gate.observe(2,6000,3)&&!gate.observe(-2,7000,3)&&!gate.observe(2,8000,3),"conflicting sessions");
    check(!gate.observe(2,11000,3)&&!gate.observe(2,12000,3)&&gate.observe(2,13000,3)==2,"stale samples reset gate");
    gate.complete(2,true);
    for(unsigned t:{14000u,15000u,16000u})check(!gate.observe(-1,t,3),"ignore short pause");
    check(gate.observe(-1,17000,3)==3,"return to manual choice after pause");
    gate.complete(AppModes::idle,false);
    for(unsigned t=18000;t<30000;t+=1000)check(!gate.observe(-1,t,3),"no immediate retry on failed save");
    check(gate.observe(-1,30000,3)==3,"one delayed retry to recover the manual mode");
    gate.complete(AppModes::idle,false);
    for(unsigned t=31000;t<48000;t+=1000)check(!gate.observe(-1,t,3),"do not keep writing a rejected profile");
    gate.rebind();
    check(!gate.observe(-1,48000,3)&&!gate.observe(-1,49000,3)&&!gate.observe(-1,50000,3)&&
          gate.observe(-1,51000,3)==3,"supported output can retry a rejected mode");
    gate.complete(AppModes::idle,true);
    gate.rebind();
    check(!gate.observe(-1,52000,3)&&!gate.observe(-1,53000,3)&&!gate.observe(-1,54000,3)&&
          !gate.observe(-1,55000,3),"accepted selection is preserved after rebind");
}
int main(){
    test_app_modes();
    unsigned cases=0,measurements=0;
    for(unsigned mode=1;mode<listening_modes.size();++mode){
        for(unsigned rate:{44100u,48000u,88200u,96000u,176400u,192000u}){
            std::array<double,3001> baseline{};
            for(unsigned count:{5u,8u,12u,16u,18u,24u,28u,31u}){
                AdvancedProfile p{};
                check(initial_listening_mode(mode,rate,count,p),"valid starting curve");
                const auto raw=AdvancedProfileCodec::encode_for_storage(p,rate);
                check(AdvancedProfileCodec::decode(raw,rate,p),"mode session round trip");
                const auto& s=p.first;
                check(!p.domain&&!p.has_dynamic()&&!s.bypass&&AdvancedProfileCodec::neutral(s),"linked stereo");
                check(s.count==count&&p.first_selected<count&&s.bands[p.first_selected].hz==3000.,"editable focus");
                for(unsigned i=1;i<count;++i)check(s.bands[i].hz>s.bands[i-1].hz,"ordered bands");
                EditorModel model;
                std::array<double,3001> curve{};
                check(model.bind(rate,s)&&model.curve(curve),"mode curve");
                check(*std::max_element(curve.begin(),curve.end())<=-.999,"static headroom");
                if(count==5)baseline=curve;
                for(unsigned i=0;i<curve.size();++i)check(std::abs(baseline[i]-curve[i])<1.e-6,"same response at all counts");
                const double bass=curve[301]-s.preamp_db,presence=curve[2176]-s.preamp_db;
                check(presence>1.4,"presence at 3 kHz");
                check(mode==2?bass>1.5:mode==1?bass< -1.8:bass< -3.,"mode bass at 40 Hz");
                if(rate==48000&&(count==12||count==31)){
                    for(unsigned channel:{0u,1u})for(double hz:{40.,280.,1100.,3000.,8500.}){
                        const auto index=std::size_t(std::lround(1000*std::log10(hz/20.)));
                        check(std::abs(measure(s,rate,hz,channel)-curve[index])<.08,"DSP follows displayed curve");
                        ++measurements;
                    }
                }
                ++cases;
            }
        }
    }
    AdvancedProfile original{};
    original.first.preamp_db=-8;
    check(!initial_listening_mode(0,48000,12,original)&&!initial_listening_mode(4,48000,12,original)&&
          !initial_listening_mode(1,48000,32,original)&&!initial_listening_mode(2,0,12,original)&&
          !initial_listening_mode(3,48000,4,original)&&original.first.preamp_db==-8,"protect music and invalid input");
    std::cout<<cases<<" listening curves, "<<measurements<<" PCM measurements\n";
}
