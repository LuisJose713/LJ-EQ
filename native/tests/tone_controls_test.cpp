#include <ljeq/tone_session.hpp>
#include <ljeq/cable_playback.hpp>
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
void session_roundtrip(){
    ljeq_settings_v1 flat{};
    check(ljeq_defaults(&flat,sizeof(flat))==LJEQ_OK);
    for(unsigned count:{12u,31u}){
        EditorModel m;
        check(m.bind(48000,flat)&&m.new_flat_layout(count));
        auto base=m.draft();
        base.bands[4].gain_db=-2.3;
        base.bands[5].enabled=0;
        base.bands[5].gain_db=3.2;
        ToneLayer layer{base,{}, {65,45}};
        check(render_tone(base,48000,layer.knobs,layer.rendered)==ToneResult::ok);
        AdvancedProfile session{};
        session.first=layer.rendered;
        const auto text=ToneSession::encode(layer,48000);
        ToneLayer restored{};
        check(!text.empty()&&ToneSession::decode(text,session,restored));
        check(restored.knobs==layer.knobs&&same_curve(restored.base,base));
        check(same_curve(restored.rendered,layer.rendered));
        ljeq_settings_v1 next{};
        check(render_tone(restored.base,48000,{},next)==ToneResult::ok&&same_curve(next,base));
        auto changed=session;changed.first.bands[4].gain_db+=.1;
        check(!ToneSession::decode(text,changed,restored));
        changed=session;changed.domain=LJEQ_EQ_LR;
        check(!ToneSession::decode(text,changed,restored));
        auto corrupt=text;corrupt[corrupt.find("65")]='9';
        check(!ToneSession::decode(corrupt,session,restored));
        check(!ToneSession::decode(text+"x",session,restored));
        check(!ToneSession::decode("off",session,restored));
        check(same_curve(restored.base,base));
        // Compare and cancel through the same latest-only cable mailbox.
        CablePlayback cable;
        check(cable.start(48000,2,session));
        std::array<float,960> pcm{};
        auto settle=[&](){
            double power=0;
            for(unsigned n=0;n<25;++n){
                for(unsigned j=0;j<480;++j)
                    pcm[2*j]=pcm[2*j+1]=float(.06*std::sin(2*std::numbers::pi*50*(n*480+j)/48000.));
                check(ljeq_process(cable.get(),pcm.data(),480)==LJEQ_OK);
                if(n>=21)for(float v:pcm)power+=double(v)*v;
            }
            check(cable.processed()==cable.requested());
            return power;
        };
        const auto before=settle();
        auto preview=session;
        for(unsigned boost:{100u,10u,90u,55u}){
            check(render_tone(base,48000,{boost,15},preview.first)==ToneResult::ok);
            check(cable.update(preview));
        }
        check(settle()>0);
        preview.first=base;
        check(cable.update(preview)&&settle()>0);
        check(cable.update(session));
        check(std::abs(10*std::log10(settle()/before))<.001);
        check(same_curve(session.first,layer.rendered));
    }
    std::cout<<"OK: session metadata, stale rejection, compare and cancel within 0.001 dB\n";
}
int main(){
    session_roundtrip();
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
