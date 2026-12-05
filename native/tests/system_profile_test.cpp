#include <ljeq/profile_codec.hpp>
#include <ljeq/system_profile.hpp>
#include <complex>
#include <iostream>
#include <stdexcept>

namespace {
constexpr std::string_view device="{99887766-5544-3322-1100-AABBCCDDEEFF}";
void check(bool value,const char* message){if(!value)throw std::runtime_error(message);}

// Reconstruct the transfer function from the text consumed by Equalizer APO.
std::array<ljeq::Coeff,LJEQ_MAX_BANDS> read_filters(const std::string& profile,unsigned expected_count){
    std::array<ljeq::Coeff,LJEQ_MAX_BANDS> result{};
    unsigned count=0;
    std::istringstream lines(profile);
    for(std::string line;std::getline(lines,line);){
        if(!line.starts_with("Filter "))continue;
        unsigned number=0;
        std::string filter;
        char colon;
        std::istringstream record(line);
        check(bool(record>>filter>>number>>colon)&&colon==':'&&number>=1&&number<=result.size(),"band index");
        std::string prefix,on,order,coefficients;int poles;
        check(bool(record>>on>>prefix>>order>>poles>>coefficients)&&on=="ON"&&prefix=="IIR"&&order=="Order"&&poles==2&&coefficients=="Coefficients","IIR declaration");
        auto& c=result[number-1];
        double a0;
        check(bool(record>>c.b0>>c.b1>>c.b2>>a0>>c.a1>>c.a2)&&a0==1,"six coefficients");
        ++count;
    }
    check(count==expected_count,"active filter count");
    return result;
}

double gain_at(const std::array<ljeq::Coeff,LJEQ_MAX_BANDS>& filters,unsigned rate,double hz){
    const auto z=std::polar(1.,-2*std::numbers::pi*hz/rate);
    std::complex<double> gain=1;
    for(const auto& c:filters)gain*=(c.b0+c.b1*z+c.b2*z*z)/(1.+c.a1*z+c.a2*z*z);
    return 20*std::log10(std::abs(gain));
}
}

int main(){
    ljeq_settings_v1 initial{};
    check(ljeq_defaults(&initial,sizeof(initial))==LJEQ_OK,"defaults");
    ljeq::EditorModel model;
    check(model.bind(48000,initial)&&model.new_flat_layout(16),"sixteen-band layout");
    auto settings=model.draft();
    settings.preamp_db=-3.5;
    settings.bands[7].hz=1000;
    settings.bands[7].gain_db=6;
    settings.mode=LJEQ_SWAP;
    settings.balance=25;
    for(const auto rate:{44100u,48000u,96000u,192000u}){
        const auto text=ljeq::system_profile(settings,rate,2,device);
        check(text.starts_with(ljeq::system_profile_header)&&text.ends_with("EndIf:\r\n"),"managed scope");
        check(text.find("Device: "+std::string(device)+"\r\nStage: post-mix\r\n")!=text.npos,"target device");
        check(text.find("If: sampleRate == "+std::to_string(rate)+" and inputChannelCount == 2\r\nChannel: all")!=text.npos,"format scope");
        check(text.find("Preamp: -3.5 dB")!=text.npos&&text.find("Copy: L=0*L+0.75*R R=1*L+0*R")!=text.npos,"preamp and stereo mapping");
        check(std::abs(gain_at(read_filters(text,1),rate,1000)-6)<1e-7,"exported bell at its center frequency");
    }
    for(unsigned i=0;i<settings.count;++i)settings.bands[i].gain_db=i%2?4.5:-7.25;
    settings.width=150;
    ljeq::Prepared expected{};
    check(ljeq::EditorModel::coefficients(settings,48000,expected),"reference EQ");
    const auto full=ljeq::system_profile(settings,48000,2,device);
    check(full.size()<=ljeq::ProfileCodec::max_bytes&&read_filters(full,16)==expected.stages,"all sixteen filters fit and match");
    settings.bands[6].gain_db+=1.25;
    settings.bands[14].enabled=0;
    const auto edited=read_filters(ljeq::system_profile(settings,48000,2,device),15);
    check(edited[6]!=expected.stages[6]&&edited[14]==ljeq::Coeff{},"edited and disabled bands");
    for(unsigned i=0;i<settings.count;++i)if(i!=6&&i!=14)check(edited[i]==expected.stages[i],"other bands retain the profile");
    settings.bypass=1;
    const auto bypass=ljeq::system_profile(settings,48000,1,device);
    check(!bypass.empty()&&bypass.find("Filter ")==bypass.npos&&bypass.find("Preamp:")==bypass.npos&&bypass.find("Copy:")==bypass.npos,"mono bypass");
    check(ljeq::system_profile(settings,48000,2,"all\r\nPreamp: 12 dB").empty(),"reject malformed device");
    check(ljeq::system_profile(settings,48000,8,device).empty()&&ljeq::system_profile(settings,8000,2,device).empty(),"reject incompatible format");
    std::cout<<"All 16 exported filters match the DSP. A +6 dB / 1 kHz bell matches at four sample rates.\n";
}
