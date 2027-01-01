// HPF, LPF, Notch, the Delta/level-match route text and the audio check.
#include <ljeq/live_ab.hpp>
#include <ljeq/direct_effect.hpp>
#include <ljeq/spectrum.hpp>
#include <limits>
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
    s.preamp_db=-7;s.width=128;s.balance=-10;s.bypass=1;
    s.bands[5].gain_db=6;s.bands[5].enabled=1;
    ljeq::flatten_static_eq(s);
    check(!s.bypass&&s.preamp_db==0&&s.width==100&&s.balance==0&&s.bands[5].enabled,"flat global controls");
    for(unsigned i=0;i<5;++i)
        check(!s.bands[i].enabled&&s.bands[i].kind==kinds[i]&&s.bands[i].hz==back.bands[i].hz&&
              s.bands[i].q==back.bands[i].q,"flatten keeps cut and notch parameters");
    ljeq::EditorModel model;
    std::array<double,601> curve{};
    check(model.bind(48000,s)&&model.curve(curve),"flatten response");
    for(double gain:curve)check(std::abs(gain)<1.e-9,"static EQ is flat from 20 Hz to 20 kHz");
    const auto cleared=ljeq::system_profile(s,48000,2,device);
    check(!cleared.empty()&&cleared.find("Filter ")==cleared.npos,"external profile is flat too");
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
void measured_comparison(){
    const auto a=flat();
    auto b=a;b.preamp_db=-6;
    auto pair=ljeq::LiveAB::start(48000,a,b);
    check(pair&&pair->matches(48000,a,b)&&!pair->matches(44100,a,b),"A/B identity");
    ljeq::ABLevel levels{};
    std::array<float,960> input{};
    for(unsigned i=0;i<480;++i)input[2*i]=input[2*i+1]=float(.1*std::sin(2*std::numbers::pi*1000*i/48000));
    const auto original=input;
    for(unsigned i=0;i<150;++i)pair->push(input,48000);
    for(unsigned i=0;i<200;++i)pair->push(input,48000,i==0);
    check(!pair->read(levels),"partial windows across a gap are not combined");
    for(unsigned i=0;i<110;++i)pair->push(input,48000);
    check(pair->read(levels)&&std::abs(levels.a_db-levels.b_db-6)<.02&&input==original,"LUFS on identical PCM");
    b.bands[2]={1000,-9,4,.85,LJEQ_BELL,1};b.preamp_db=0;
    check(!pair->matches(48000,a,b),"filter edit invalidates a measurement");
    pair=ljeq::LiveAB::start(48000,a,b);
    for(unsigned i=0;i<305;++i)pair->push(input,48000);
    check(pair->read(levels)&&std::abs(levels.a_db-levels.b_db-9)<.1,"match programme audio, not pink noise");
    pair=ljeq::LiveAB::start(48000,a,b);input.fill(0);
    for(unsigned i=0;i<305;++i)pair->push(input,48000);
    check(!pair->read(levels),"silence has no A/B level");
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
    ljeq::EqMetrics metrics;
    check(check_audio.verdict(curve,&metrics)==ljeq::EqEvidence::verified,"curve found in the output");
    check(metrics.bands>=8&&metrics.observations==40&&metrics.rms_error_db<1.0,"shape error in dB");
    auto invalid=curve;
    std::fill(invalid.begin(),invalid.end(),std::numeric_limits<double>::quiet_NaN());
    check(check_audio.verdict(invalid)==ljeq::EqEvidence::waiting,"invalid response cannot verify");
    check(check_audio.verdict(level)==ljeq::EqEvidence::flat_curve,"a flat curve cannot be proved");
    check_audio.reset();
    for(unsigned i=0;i<ljeq::EqCheck::required;++i)check_audio.add(*in,*same);
    check(check_audio.verdict(curve)==ljeq::EqEvidence::no_effect,"output without the curve");
    check_audio.reset();
    for(unsigned i=0;i<ljeq::EqCheck::required;++i)check_audio.add(*out,*in);
    check(check_audio.verdict(curve)==ljeq::EqEvidence::unclear,"an unrelated difference proves nothing");

    ljeq::AdvancedProfile profile{};profile.first=settings;
    using Live=ljeq::LiveEqCheck;
    using Verdict=ljeq::EqEvidence;
    check(Live::comparable(profile),"plain stereo is comparable");
    profile.domain=LJEQ_EQ_LR;
    check(!Live::comparable(profile),"identical visible bands on split channels cannot inherit verification");
    profile.domain=0;profile.first.balance=10;
    check(!Live::comparable(profile),"balance changes the signal");
    profile.first.balance=0;profile.first.bypass=1;
    check(!Live::comparable(profile),"bypass invalidates verification");
    profile.first.bypass=0;profile.dynamic[0]=ljeq::default_dynamic_band();profile.dynamic[0].enabled=1;
    check(!Live::comparable(profile),"dynamic EQ invalidates a static comparison");

    Live live;
    std::uint64_t now=100;
    auto feed=[&](ljeq_spectrum_v1& output,unsigned iterations,bool post=true){
        for(unsigned i=0;i<iterations;++i){
            now+=50;in->end_frame+=2400;output.end_frame+=2400;
            live.update(now,48000,post,*in,output,curve);
        }
        return live.evidence();
    };
    check(feed(*out,18)==Verdict::waiting,"wait for the new curve before accumulating evidence");
    check(feed(*out,ljeq::EqCheck::required-1)==Verdict::waiting,"settling samples do not count");
    check(feed(*out,1)==Verdict::verified,"live verification needs the full window");
    auto count=live.details().observations;
    live.update(now+1,48000,true,*in,*out,curve);
    check(count==live.details().observations&&count==40,"duplicate frame cannot inflate confidence");
    now+=400;
    live.update(now,48000,true,*in,*out,curve);
    check(live.evidence()==Verdict::waiting,"a frozen spectrum expires");
    check(live.details().bands==0&&live.details().observations==0,"expired metrics are cleared");
    check(feed(*out,60)==Verdict::verified,"fresh pairs can verify again");
    live.update(now,96000,true,*in,*out,curve);
    check(live.evidence()==Verdict::waiting,"old FFTs are invalid at a new mix rate");
    check(feed(*out,60)==Verdict::verified,"fresh sequence");
    check(feed(*out,1,false)==Verdict::waiting,"same endpoint with a different stage");
    live.reset();
    check(feed(*same,60,false)==Verdict::unclear,"pre-mix equality is inconclusive");
    live.reset();
    check(feed(*same,60)==Verdict::no_effect,"post-mix evidence");
    live.reset(); // an edit, unavailable input, competing endpoint or route loss
    check(live.evidence()==Verdict::waiting&&feed(*same,40)==Verdict::waiting,"reset drops verdict and history");
    check(feed(*same,20)==Verdict::no_effect,"collect a new verdict");
    in->end_frame=0;
    check(feed(*same,1)==Verdict::waiting,"capture restart invalidates the previous window");
    check(feed(*same,60)==Verdict::no_effect,"fresh audio after restart");
    silence->end_frame=same->end_frame;
    check(feed(*silence,10)==Verdict::waiting,"silent output cannot keep a verdict alive");
}
void sparse_verification(){
    // The live IN and OUT taps use 2048 points. At 192 kHz, 93.75 Hz
    // separates bins. A single low bin must not vote for two bands.
    auto spectrum=std::make_unique<ljeq_spectrum_v1>();
    spectrum->rate=192000;spectrum->fft_size=2048;spectrum->bins=1025;
    for(unsigned bin:{1u,2u,3u,4u,5u,7u,10u})
        spectrum->left[bin]=spectrum->right[bin]=.025f;
    ljeq::EqCheck check_audio;
    for(unsigned i=0;i<ljeq::EqCheck::required;++i)check(check_audio.add(*spectrum,*spectrum),"sparse spectra");
    std::array<double,512> curve{};
    for(unsigned i=0;i<curve.size();++i)curve[i]=double(i)/20.-12.;
    ljeq::EqMetrics detail;
    const auto verdict=check_audio.verdict(curve,&detail);
    check(detail.bands==7&&verdict==ljeq::EqEvidence::unclear,"seven distinct FFT bins cannot verify eight bands");
    auto different=std::make_unique<ljeq_spectrum_v1>(*spectrum);
    different->fft_size=1024;different->bins=513;
    check(!check_audio.add(*spectrum,*different),"different FFT grids cannot vote as a pair");
}
// Independent PCM path: compare the editor response with measured spectra
// from the streaming engine. No analytical response is fed to the output tap.
void verify_pcm(unsigned rate,unsigned n=8192){
    constexpr unsigned block=64;
    auto settings=flat();
    settings.bands[0]={180,8,.85,1,LJEQ_BELL,1};
    settings.bands[1]={3000,-8,.85,1,LJEQ_BELL,1};
    settings.preamp_db=-10;
    ljeq::EditorModel editor;
    std::array<double,1025> curve{};
    check(editor.bind(rate,settings)&&editor.curve(curve),"editor response for PCM");
    ljeq::DirectEffect effect;
    check(effect.lock(rate,2,block,settings)==LJEQ_OK,"lock PCM route");
    auto fft=std::make_unique<ljeq::Spectrum>();
    check(fft->configure(rate,n),"PCM analyzer");
    auto frame=std::make_unique<ljeq::Spectrum::Frame>();
    auto input=std::make_unique<ljeq_spectrum_v1>(),output=std::make_unique<ljeq_spectrum_v1>();
    const auto analyze=[&](std::span<const float> pcm,ljeq_spectrum_v1& spectrum){
        check(fft->analyze(pcm,2,*frame),"PCM spectrum");
        spectrum.rate=rate;spectrum.fft_size=n;spectrum.bins=frame->bins;
        std::copy_n(frame->left.begin(),frame->bins,spectrum.left);
        std::copy_n(frame->right.begin(),frame->bins,spectrum.right);
    };
    std::vector<float> in(n*2),out(n*2);
    uint32_t seed=17;
    ljeq::EqCheck audible,unprocessed;
    for(unsigned packet=0;packet<ljeq::EqCheck::required;++packet){
        for(auto& v:in){
            seed=1664525u*seed+1013904223u;
            v=(float(seed>>8)/16777216.f-.5f)*.1f;
        }
        for(unsigned i=0;i<n;i+=block){
            const auto src=std::span(in).subspan(2*i,2*block);
            auto dst=std::span(out).subspan(2*i,2*block);
            check(effect.process(src,dst,block).status==LJEQ_OK,"process PCM route");
        }
        analyze(in,*input);analyze(out,*output);
        check(audible.add(*input,*output)&&unprocessed.add(*input,*input),"collect PCM pairs");
    }
    ljeq::EqMetrics metrics;
    check(audible.verdict(curve,&metrics)==ljeq::EqEvidence::verified&&metrics.rms_error_db<.75,"real FFT confirms processed PCM");
    check(unprocessed.verdict(curve)==ljeq::EqEvidence::no_effect,"raw PCM cannot pass as processed");
}
}
int main(){
    try{responses();storage_and_export();listening();verification();sparse_verification();verify_pcm(48000);verify_pcm(192000);verify_pcm(192000,2048);measured_comparison();}
    catch(const std::exception& e){std::cerr<<e.what()<<'\n';return 1;}
    std::cout<<"filters, listening aids and audio check passed\n";return 0;
}
