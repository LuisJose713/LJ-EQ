#include <ljeq/tone_controls.hpp>
#include <ljeq/direct_effect.hpp>
#include <ljeq/system_profile.hpp>
#include <cmath>
#include <iostream>
#include <numbers>
#include <stdexcept>
using namespace ljeq;
void check(bool yes){if(!yes)throw std::runtime_error("tone controls regression");}
// Correlated input isolates Mid. Opposite-polarity input isolates Side.
double transfer(const AdvancedProfile& p,unsigned fs,bool side,double hz){
    DirectEffect effect;
    check(effect.lock(fs,2,64,p.first)==LJEQ_OK);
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
    unsigned cases=0;
    for(unsigned rate:{44100u,48000u,96000u,192000u})for(unsigned count:{5u,8u,14u,15u,16u,29u,30u,31u}){
        ljeq_settings_v1 s{};
        check(ljeq_defaults(&s,sizeof(s))==LJEQ_OK);
        EditorModel m;check(m.bind(rate,s)&&m.new_flat_layout(count));
        s=m.draft();s.preamp_db=-7;s.bands[2].enabled=0;s.bands[2].gain_db=5;
        for(ToneControls knobs: {ToneControls{100,0},{0,100},{50,75},{100,100},{0,0}}){
            AdvancedProfile p{};
            check(render_tone(s,rate,knobs,p.first)==ToneResult::ok);
            // Headroom rounds attenuation up to a tenth of a dB, including numerical residue at DC.
            check(p.first.preamp_db<=-7&&p.first.preamp_db>=-7.1&&p.first.count<=LJEQ_MAX_BANDS&&p.first.bands[2].enabled==0&&p.first.bands[2].gain_db==5);
            check(p.first.width==s.width&&p.first.mode==s.mode&&p.first.balance==s.balance);
            check(same_curve(p.first,s)==!knobs.active());
            check(m.bind(rate,p.first));std::array<double,3001> db{};check(m.curve(db));
            check(*std::max_element(db.begin(),db.end())<=-1.);
            if(count==8&&rate==48000){
                for(bool side:{true,false})for(double hz:{40.,2700.,12000.}){
                    const auto measured=transfer(p,rate,side,hz);
                    const auto idx=std::size_t(std::lround(1000*std::log10(hz/20.)));
                    check(std::abs(measured-db[idx])<.07);
                    if(hz==40.)check(std::abs((measured-p.first.preamp_db)-knobs.bass*.06)<.65);
                    if(hz==12000.)check(std::abs((measured-p.first.preamp_db)-knobs.fidelity*.028)<.5);
                }
            }
            ++cases;
        }
    }
    ljeq_settings_v1 s{},out{};check(ljeq_defaults(&s,sizeof(s))==LJEQ_OK);
    check(render_tone(s,48000,{100,100},out)==ToneResult::ok&&out.preamp_db<=-7.);
    const auto saved=out;
    check(render_tone(s,48000,{101,0},out)==ToneResult::invalid&&same_curve(saved,out));
    s.count=LJEQ_MAX_BANDS;for(auto& b:s.bands)b={500,1,1,.85,LJEQ_BELL,1};
    check(render_tone(s,48000,{80,50},out)==ToneResult::capacity&&same_curve(saved,out));
    s.count=5;s.bands[0].gain_db=24;
    check(render_tone(s,48000,{80,50},out)==ToneResult::headroom&&same_curve(saved,out));
    std::cout<<"OK: "<<cases<<" independent and combined effect settings, 30 PCM transfers and refusal paths\n";
}
