#include <ljeq/profile_codec.hpp>
#include <ljeq/system_profile.hpp>
#include <iostream>
#include <stdexcept>

namespace {
constexpr std::string_view device="{99887766-5544-3322-1100-AABBCCDDEEFF}";
void check(bool value,const char* message){if(!value)throw std::runtime_error(message);}
struct Filter {std::string kind;double hz=0,gain=0,q=0;bool enabled=false;};
std::array<Filter,LJEQ_MAX_BANDS> parse(const std::string& profile,unsigned expected){
    std::array<Filter,LJEQ_MAX_BANDS> result{};
    unsigned count=0;
    std::istringstream lines(profile);
    for(std::string line;std::getline(lines,line);){
        if(!line.starts_with("Filter "))continue;
        std::string word,on,fc,hz,gain,db,q;unsigned index=0;char colon=0;
        std::istringstream row(line);
        check(bool(row>>word>>index>>colon)&&index>=1&&index<=result.size()&&colon==':',"index");
        auto& f=result[index-1];
        check(bool(row>>on>>f.kind>>fc>>f.hz>>hz>>gain>>f.gain>>db>>q>>f.q)&&on=="ON"&&fc=="Fc"&&hz=="Hz"&&gain=="Gain"&&db=="dB"&&q=="Q","APO filter declaration");
        f.enabled=true;++count;
    }
    check(count==expected,"active filter count");return result;
}
double response(const ljeq::Coeff& c,unsigned rate,double hz){
    const auto z=std::polar(1.,-2*std::numbers::pi*hz/rate);
    return 20*std::log10(std::abs((c.b0+c.b1*z+c.b2*z*z)/(1.+c.a1*z+c.a2*z*z)));
}
}
int main(){
    ljeq_settings_v1 initial{};
    check(ljeq_defaults(&initial,sizeof(initial))==LJEQ_OK,"defaults");
    ljeq::EditorModel model;
    check(model.bind(48000,initial)&&model.new_flat_layout(LJEQ_MAX_BANDS),"full bank");
    auto s=model.draft();s.preamp_db=-3.5;
    for(unsigned i=0;i<s.count;++i){s.bands[i].gain_db=i%2?4.5:-7.25;s.bands[i].q=.5+i*.2;s.bands[i].slope=.7;}
    const auto text=ljeq::system_profile(s,48000,2,device);
    check(text.starts_with(ljeq::system_profile_header)&&text.find("Device: "+std::string(device))!=text.npos,"target endpoint");
    check(text.find("sampleRate ==")==text.npos&&text.find("Preamp: -3.500000000000 dB")!=text.npos,"no exact-rate gate");
    check(text.size()<=ljeq::AdvancedProfileCodec::max_bytes,"profile size");
    auto filters=parse(text,s.count);
    for(unsigned rate:{44100u,48000u,96000u,192000u}){
        check(ljeq::system_profile(s,rate,2,device)==text,"identical parameter export at different rates");
        auto decoded=s;
        for(unsigned i=0;i<s.count;++i){
            const auto& f=filters[i];auto& b=decoded.bands[i];
            b.hz=f.hz;b.gain_db=f.gain;
            if(f.kind=="PK"){b.kind=LJEQ_BELL;b.q=f.q;}
            else {b.kind=f.kind=="LSC"?LJEQ_LOW:LJEQ_HIGH;const double a=std::pow(10.,f.gain/40.);b.slope=1./(1.+(1./(f.q*f.q)-2.)/(a+1./a));}
            check(b.kind==s.bands[i].kind,"filter kind");
        }
        ljeq::Prepared reference{},actual{};
        check(ljeq::EditorModel::coefficients(s,rate,reference)&&ljeq::EditorModel::coefficients(decoded,rate,actual),"reconstruct biquads");
        for(unsigned i=0;i<s.count;++i)for(double hz:{40.,100.,1000.,8000.,16000.})
            check(std::abs(response(reference.stages[i],rate,hz)-response(actual.stages[i],rate,hz))<1e-6,"response parity");
    }
    for(unsigned i=0;i<s.count;++i){
        auto changed=s;changed.bands[i].gain_db=i%2?24:-24;
        const auto f=parse(ljeq::system_profile(changed,48000,2,device),s.count);
        check(f[i].gain==changed.bands[i].gain_db&&f[i].gain!=filters[i].gain,"manual edit reaches exported filter");
        for(unsigned j=0;j<s.count;++j)if(j!=i)check(f[j].gain==filters[j].gain&&f[j].hz==filters[j].hz&&f[j].q==filters[j].q,"other bands unchanged");
    }
    s.bands[14].enabled=0;check(!parse(ljeq::system_profile(s,48000,2,device),s.count-1)[14].enabled,"disabled band omitted");
    s.bypass=1;check(parse(ljeq::system_profile(s,48000,2,device),0)[0].enabled==false,"bypass");
    check(ljeq::system_profile(s,48000,8,device).empty()&&ljeq::system_profile(s,8000,2,device).empty(),"invalid formats");
    check(ljeq::system_profile(s,48000,2,"all\r\nPreamp: 12 dB").empty(),"reject injected commands");
    ljeq::AdvancedProfile split{};split.domain=LJEQ_EQ_LR;split.first=split.second=initial;
    split.first.preamp_db=-3;split.second.preamp_db=-7;
    split.first.bands[3].gain_db=-9;split.second.bands[3].gain_db=6;
    const auto lr=ljeq::system_profile(split,48000,2,device);
    check(lr.find("Channel: L\r\nPreamp: -3.000000000000")!=lr.npos,"left preamp");
    check(lr.find("Channel: R\r\nPreamp: -7.000000000000")!=lr.npos,"right preamp");
    check(lr.find("Gain -9.000000000000")<lr.find("Channel: R\r\n"),"left filter scoped");
    check(lr.find("Gain 6.000000000000")>lr.find("Channel: R\r\n")&&lr.find("Gain 6.000000000000")!=lr.npos,"right filter scoped");
    check(lr.find("Copy:")==lr.npos,"LR has no matrix");
    const auto protected_lr=ljeq::safe_system_profile(split,48000,2,device,ljeq::ApoStage::post_mix,37.);
    check(protected_lr.find("Preamp: -40.000000000000")!=lr.npos&&
          protected_lr.find("Preamp: -44.000000000000")!=lr.npos,"runtime trim preserves relative gain");
    check(ljeq::safe_system_profile(split,48000,2,device,ljeq::ApoStage::post_mix,-1.)==
          ljeq::system_profile_header,"reject gain through trim");
    split.domain=LJEQ_EQ_MS;
    const auto ms=ljeq::system_profile(split,48000,2,device);
    check(ms.find("Copy: L=0.5*L+0.5*R R=0.5*L+-0.5*R")<ms.find("Channel: L\r\n"),"encode before filters");
    check(ms.find("Copy: L=L+R R=L+-1.0*R")>ms.find("Channel: R\r\n")&&ms.find("Copy: L=L+R R=L+-1.0*R")!=ms.npos,"decode after filters");
    check(ljeq::system_profile(split,48000,1,device).empty(),"no split on mono");
    split.second.width=90;check(ljeq::system_profile(split,48000,2,device).empty(),"reject ambiguous routing");
    ljeq::AdvancedProfile routed{};routed.first=initial;
    routed.first.bands[0].gain_db=-12;
    const auto pre=ljeq::system_profile(routed,48000,2,device,ljeq::ApoStage::pre_mix);
    check(pre.find("Stage: pre-mix\r\n")!=pre.npos&&pre.find("Stage: post-mix")==pre.npos&&pre.find("Gain -12.000000000000")!=pre.npos,"pre-mix fallback retains actual band gain");
    routed.first.bypass=0;
    const auto normal=ljeq::system_profile(routed,48000,2,device,ljeq::ApoStage::pre_mix);
    const auto probe=ljeq::diagnostic_profile(routed,48000,2,device,ljeq::ApoStage::pre_mix);
    check(probe.starts_with(normal)&&probe.ends_with("Preamp: -18 dB\r\n"),"probe appends relative attenuation");
    check(ljeq::diagnostic_profile(routed,48000,2,"all",ljeq::ApoStage::post_mix).empty(),"probe cannot target every device");
    check(ljeq::system_profile(routed,48000,2,device,ljeq::ApoStage::pre_mix)==normal,"probe leaves profile unchanged");
    constexpr std::string_view next_device="{12345678-1234-ABCD-1234-123456789ABC}";
    const auto next=ljeq::safe_system_profile(routed,48000,2,next_device,ljeq::ApoStage::post_mix);
    check(next.find(next_device)!=next.npos&&next.find(device)==next.npos,"device switch replaces previous endpoint");
    check(ljeq::safe_system_profile(routed,48000,2,"")==ljeq::system_profile_header,"disconnect clears old filters");
    check(ljeq::safe_system_profile(routed,48000,8,next_device)==ljeq::system_profile_header,"unsupported layout clears old filters");
    check(ljeq::safe_system_profile(routed,8000,2,next_device)==ljeq::system_profile_header,"unsupported rate clears old filters");
    split.second.width=100;
    check(ljeq::safe_system_profile(split,48000,0,next_device)==ljeq::system_profile_header,"unknown channels cannot publish split filters");
    check(ljeq::safe_system_profile(split,48000,1,next_device)==ljeq::system_profile_header,"mono cannot retain old split filters");
    std::cout<<"31 manual band edits, four rates and independent stereo export ordering.\n";
}
