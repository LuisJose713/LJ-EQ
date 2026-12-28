// HPF, LPF, Notch, the Delta/level-match route text and the audio check.
#include <ljeq/editor_model.hpp>
#include <ljeq/eq_verification.hpp>
#include <ljeq/profile_codec.hpp>
#include <ljeq/system_profile.hpp>
#include <complex>
#include <iostream>
#include <memory>
#include <numbers>
#include <stdexcept>
#include <vector>

namespace {
constexpr std::string_view device="{99887766-5544-3322-1100-AABBCCDDEEFF}";
void check(bool value,const char* message){if(!value)throw std::runtime_error(message);}
unsigned occurrences(const std::string& text,std::string_view part){
    unsigned n=0;for(auto at=text.find(part);at!=text.npos;at=text.find(part,at+part.size()))++n;return n;
}
double db(const ljeq::Prepared& p,double hz){
    const auto z=std::polar(1.,-2*std::numbers::pi*hz/p.rate);
    std::complex<double> h=1;
    for(std::size_t i=0;i<p.count;++i){const auto& c=p.stages[i];h*=(c.b0+c.b1*z+c.b2*z*z)/(1.+c.a1*z+c.a2*z*z);}
    return 20*std::log10(std::max(1.e-12,std::abs(h)));
}
ljeq_settings_v1 flat(){
    ljeq_settings_v1 s{};
    check(ljeq_defaults(&s,sizeof(s))==LJEQ_OK,"defaults");
    for(unsigned i=0;i<s.count;++i)s.bands[i].gain_db=0;
    s.preamp_db=0;return s;
}
ljeq_settings_v1 one(unsigned kind,double hz,double q){
    auto s=flat();auto& b=s.bands[0];b.kind=kind;b.hz=hz;b.q=q;b.gain_db=0;b.enabled=1;return s;
}
ljeq::Prepared prepared(const ljeq_settings_v1& s){
    ljeq::Prepared p{};check(ljeq::EditorModel::coefficients(s,48000,p),"coefficients");return p;
}
void responses(){
    const double q=ljeq::default_cut_q;
    for(const bool high:{true,false}){
        const auto gentle=prepared(one(high?LJEQ_HPF:LJEQ_LPF,1000,q));
        const auto steep=prepared(one(high?LJEQ_HPF24:LJEQ_LPF24,1000,q));
        check(std::abs(db(gentle,1000)+3.01)<.05&&std::abs(db(steep,1000)+3.01)<.05,"-3 dB at the corner");
        const double stop=high?125:4000,next=high?62.5:8000,pass=high?8000:100;
        check(std::abs(db(gentle,pass))<.1&&std::abs(db(steep,pass))<.1,"pass band stays flat");
        const double a=db(gentle,stop)-db(gentle,next),b=db(steep,stop)-db(steep,next);
        check(a>11&&a<(high?13.:16.),"12 dB per octave");
        check(b>23&&b<(high?25.:32.),"24 dB per octave");
    }
    const auto notch=prepared(one(LJEQ_NOTCH,1000,4));
    check(db(notch,1000)<-60,"notch depth");
    check(db(notch,250)>-.3&&db(notch,4000)>-.3,"notch stays narrow");
    // A filter has no gain: a stored value must not change its response.
    auto with_gain=one(LJEQ_HPF,1000,q);with_gain.bands[0].gain_db=12;
    check(std::abs(db(prepared(with_gain),8000))<.1,"filters ignore gain");
    auto off=one(LJEQ_HPF24,1000,q);off.bands[0].enabled=0;
    check(std::abs(db(prepared(off),100))<1.e-9,"disabled filter");
}
void storage_and_export(){
    auto s=flat();
    const unsigned kinds[]={LJEQ_HPF,LJEQ_LPF,LJEQ_NOTCH,LJEQ_HPF24,LJEQ_LPF24};
    for(unsigned i=0;i<5;++i){s.bands[i].kind=kinds[i];s.bands[i].enabled=1;s.bands[i].q=kinds[i]==LJEQ_NOTCH?4:ljeq::default_cut_q;}
    const auto raw=ljeq::ProfileCodec::encode(s,0,48000,true);
    ljeq_settings_v1 back{};unsigned selected=1;
    check(!raw.empty()&&ljeq::ProfileCodec::decode(raw,48000,back,selected)&&selected==0,"round trip");
    for(unsigned i=0;i<s.count;++i)check(back.bands[i].kind==s.bands[i].kind&&back.bands[i].hz==s.bands[i].hz&&
        back.bands[i].q==s.bands[i].q&&back.bands[i].enabled==s.bands[i].enabled,"kinds survive");
    const auto text=ljeq::system_profile(s,48000,2,device);
    check(occurrences(text," ON HPQ ")==3&&occurrences(text," ON LPQ ")==3&&occurrences(text," ON NO ")==1,
          "one section per 12 dB, two per 24 dB");
}
void listening(){
    ljeq::AdvancedProfile profile{};profile.first=flat();profile.first.preamp_db=-6;profile.first.bands[2].gain_db=4;
    const auto stage=ljeq::ApoStage::post_mix;
    const auto plain=ljeq::monitored_profile(profile,48000,2,device,stage,0,{});
    check(plain==ljeq::system_profile(profile,48000,2,device,stage,0),"no listening aid changes nothing");
    const auto matched=ljeq::monitored_profile(profile,48000,2,device,stage,0,{false,3});
    check(matched.find("Preamp: -9.000000000000 dB")!=matched.npos,"level match only lowers");
    check(ljeq::monitored_profile(profile,48000,2,device,stage,0,{false,-3}).empty(),"never boosts");

    const auto delta=ljeq::monitored_profile(profile,48000,2,device,stage,0,{true,0});
    const auto dry=delta.find("Copy: LJDL=L LJDR=R"),filter=delta.find("Filter "),
        minus=delta.find("Copy: L=L+-1.0*LJDL R=R+-1.0*LJDR"),level=delta.find("Preamp: -6.000000000000 dB");
    check(dry!=delta.npos&&filter!=delta.npos&&minus!=delta.npos&&level!=delta.npos,"delta parts");
    check(dry<filter&&filter<minus&&minus<level,"dry copy, curve, subtraction, then level");
    check(occurrences(delta,"Preamp:")==1,"preamp applied once");
    const auto last_block=delta.rfind("If: inputChannelCount",minus);
    check(delta.substr(dry,last_block-dry).find("Channel: all")==std::string::npos,"the dry copy is never filtered");
    check(occurrences(delta,"If:")==occurrences(delta,"EndIf:")*2,"balanced conditions");
    check(ljeq::delta_profile(profile,48000,1,device).empty(),"delta needs stereo");

    ljeq::AdvancedProfile split{};split.domain=LJEQ_EQ_MS;split.first=flat();split.second=flat();
    split.first.bands[1].gain_db=3;split.second.bands[3].gain_db=-3;
    const auto ms=ljeq::delta_profile(split,48000,2,device);
    check(ms.find("LJDL")!=ms.npos&&ms.find("Copy: L=L+R R=L+-1.0*R")<ms.find("Copy: L=L+-1.0*LJDL"),
          "M/S is decoded before the subtraction");
}
void verification(){
    auto settings=flat();settings.bands[0]={100,9,1,1,LJEQ_BELL,1};settings.bands[1]={3000,-9,1,1,LJEQ_BELL,1};
    const auto p=prepared(settings);
    std::vector<double> curve(512),level(512,-4.);
    for(std::size_t i=0;i<curve.size();++i)curve[i]=db(p,20*std::pow(1000.,double(i)/(curve.size()-1)));
    auto in=std::make_unique<ljeq_spectrum_v1>(),out=std::make_unique<ljeq_spectrum_v1>(),same=std::make_unique<ljeq_spectrum_v1>(),
        silence=std::make_unique<ljeq_spectrum_v1>();
    for(auto* s:{in.get(),out.get(),same.get(),silence.get()}){s->rate=48000;s->fft_size=4096;s->bins=2049;}
    for(unsigned k=0;k<in->bins;++k){
        const double hz=k*48000./4096,gain=std::pow(10.,(db(p,std::max(20.,hz))-4)/20);
        in->left[k]=in->right[k]=.02f;
        out->left[k]=out->right[k]=float(.02*gain);
        same->left[k]=same->right[k]=.011f; // Only the volume differs.
    }
    ljeq::EqCheck check_audio;
    check(!check_audio.add(*silence,*silence)&&check_audio.count()==0,"silence is ignored");
    check(check_audio.verdict(curve)==ljeq::EqEvidence::waiting,"waits for signal");
    for(unsigned i=0;i<ljeq::EqCheck::required;++i)check(check_audio.add(*in,*out),"signal");
    check(check_audio.verdict(curve)==ljeq::EqEvidence::verified,"curve found in the output");
    check(check_audio.verdict(level)==ljeq::EqEvidence::flat_curve,"a flat curve cannot be proved");
    check_audio.reset();
    for(unsigned i=0;i<ljeq::EqCheck::required;++i)check_audio.add(*in,*same);
    check(check_audio.verdict(curve)==ljeq::EqEvidence::no_effect,"output without the curve");
    check_audio.reset();
    for(unsigned i=0;i<ljeq::EqCheck::required;++i)check_audio.add(*out,*in);
    check(check_audio.verdict(curve)==ljeq::EqEvidence::unclear,"an unrelated difference proves nothing");
}
}
int main(){
    try{responses();storage_and_export();listening();verification();}
    catch(const std::exception& e){std::cerr<<e.what()<<'\n';return 1;}
    std::cout<<"filters, listening aids and audio check passed\n";return 0;
}
