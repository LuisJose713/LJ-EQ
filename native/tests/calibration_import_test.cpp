#include <ljeq/calibration_import.hpp>
#include <ljeq/autoeq.hpp>
#include <ljeq/room_measurement.hpp>
#include <memory>
#include <source_location>
#include <iostream>
#include <stdexcept>
#include <string>
using namespace ljeq;
int main() try{
    unsigned checks=0;
    auto check=[&](bool ok,std::source_location at=std::source_location::current()){
        ++checks;if(!ok)throw std::runtime_error("calibration regression at line "+std::to_string(at.line()));
    };
    CalibrationDraft d{};
    const std::string good="\xef\xbb\xbf# example\r\nPreamp: -6.2 dB\r\nFilter 1: ON PK Fc 105 Hz Gain -2.4 dB Q 0.70\r\nFilter 3: OFF PK Fc 1000 Hz Gain +3 dB Q 2\n";
    check(parse_calibration(good,d).error==CalibrationError::ok);
    check(d.count==2&&d.has_preamp&&d.preamp_db==-6.2);
    check(d.bands[0].hz==105&&d.bands[0].gain_db==-2.4&&d.bands[0].q==.70&&d.bands[0].enabled);
    check(!d.bands[1].enabled&&d.bands[1].gain_db==3);
    for(const auto& invalid:{std::string(""),std::string("Preamp: -2 dB"),good+"Filter 1: ON PK Fc 100 Hz Gain 0 dB Q 1",good+"Preamp: -2 dB",good+"Include: other.txt",good+"Channel: L",good+"Filter 4: ON LSC Fc 100 Hz Gain 2 dB Q .7",good+"Filter 4: ON PK Fc 10 Hz Gain 0 dB Q 1",good+"Filter 4: ON PK Fc 100 Hz Gain 25 dB Q 1",good+"Filter 4: ON PK Fc 100 Hz Gain 0 dB Q 11",good+"Filter 4: ON PK Fc nan Hz Gain 0 dB Q 1",good+"Filter 4: ON PK Fc 100 Hz Gain 0 dB Q 1 extra",good+"Filter 32: ON PK Fc 100 Hz Gain 0 dB Q 1",std::string(16385,'x')}){
        check(parse_calibration(invalid,d).error!=CalibrationError::ok);
        check(d.count==2&&d.preamp_db==-6.2&&d.bands[0].hz==105&&!d.bands[1].enabled);
    }
    std::string full;
    for(unsigned i=1;i<=LJEQ_MAX_BANDS;++i)full+="Filter "+std::to_string(i)+": ON PK Fc 1000 Hz Gain 0 dB Q 1\n";
    check(parse_calibration(full,d).error==CalibrationError::ok&&d.count==LJEQ_MAX_BANDS&&!d.has_preamp);
    check(parse_calibration("Filter 1: ON PK Fc 20 Hz Gain -24 dB Q .25\nFilter 2: ON PK Fc 20000 Hz Gain 24 dB Q 10",d).error==CalibrationError::ok&&d.count==2);

    // AutoEQ preview is atomic, preserves disabled filters and honors the
    // editor's shelf slope convention and the engine's preamp limit.
    AutoEqCurve profile{};
    const auto import=[&](std::string_view raw,unsigned rate=48000){
        return import_autoeq_curve(raw,rate,profile).error;
    };
    auto shelves=good+"Filter 2: ON LSC Fc 85 Hz Gain 3.5 dB Q 0.707\r\n"
                      "Filter 4: ON HSC Fc 8000 Hz Gain -2.0 dB Q 0.6\r\n";
    check(import(shelves)==CalibrationError::ok);
    check(!profile.graphic&&profile.source_count==4&&profile.settings.count==studio_min_bands);
    check(profile.settings.preamp_db==-6.2);
    const auto find_band=[](const ljeq_settings_v1& s,double hz)->const ljeq_band_v1*{
        for(unsigned k=0;k<s.count;++k)if(s.bands[k].hz==hz)return &s.bands[k];
        return nullptr;
    };
    const auto* low=find_band(profile.settings,85);
    const auto* high=find_band(profile.settings,8000);
    const auto* disabled=find_band(profile.settings,1000);
    check(low&&low->kind==LJEQ_LOW&&low->slope>.999&&low->slope<=1.);
    check(high&&high->kind==LJEQ_HIGH&&high->slope>.7&&high->slope<.75);
    check(disabled&&!disabled->enabled&&disabled->gain_db==3);
    check(import("Filter 1: ON PK Fc 1000 Hz Gain 12 dB Q 1")==CalibrationError::ok);
    check(profile.settings.preamp_db<=-13&&profile.settings.preamp_db>=-13.1);
    check(import("Filter 1: ON PK Fc 1000 Hz Gain 24 dB Q 1")==CalibrationError::headroom);
    check(import("Filter 1: ON LSC Fc 100 Hz Gain 1 dB Q 1")==CalibrationError::range);
    check(import("GraphicEQ: 20 -4; 20000 -4;")==CalibrationError::ok);
    check(profile.graphic&&profile.settings.count==31&&profile.settings.preamp_db==-4&&profile.error_db<1e-5);
    check(import("\xef\xbb\xbf# Example\r\nPreamp: -3 dB\r\nGraphicEQ: 20 -2; 100 -3; 1500 0; 20000 -2",44100)==CalibrationError::ok);
    check(profile.source_count==4&&profile.error_db<.5&&profile.settings.preamp_db==-3);
    for(auto raw:{"GraphicEQ: 19 0; 20000 0","GraphicEQ: 20 0; 20 1","GraphicEQ: 20 25; 30 2",
            "GraphicEQ: 20 1; 30 -1\nInclude: other.txt","GraphicEQ: 20 -1; 30 -1\nGraphicEQ: 100 0; 200 1",
            "GraphicEQ: 20 0; 30 1 extra","GraphicEQ: 20 0;; 30 1","GraphicEQ: 1000 -20; 1000.01 0",
            "GraphicEQ: 20 0; 30 1\nFilter 1: ON PK Fc 1000 Hz Gain 1 dB Q 1"}){
        check(import(raw)!=CalibrationError::ok);
        check(profile.graphic&&profile.source_count==4&&profile.settings.preamp_db==-3);
    }
    check(import(shelves,32000)==CalibrationError::range);
    check(import(std::string("GraphicEQ: 20 0; 30 0")+'\0')==CalibrationError::syntax);
    check(import(std::string(16385,'x'))==CalibrationError::size);

    // Matched program envelopes and rejection of unreliable measurements.
    RoomPowers source{},mic{};
    for(unsigned k=0;k<room_epochs;++k){
        source.windows[k]=mic.windows[k]=1;
        source.power[k].fill(.001*(k%2?1:4));
        mic.power[k].fill(.1*source.power[k][0]);
    }
    ljeq_settings_v1 current{};
    current.abi_version=LJEQ_ABI_VERSION;current.struct_size=sizeof(current);
    current.width=100;current.count=studio_min_bands;current.preamp_db=-3;
    for(unsigned i=0;i<current.count;++i)current.bands[i]={spread_hz(i,current.count),0,1,.85,LJEQ_BELL,1};
    current.bands[0]={83,0,1,.8,LJEQ_HPF,1};
    current.bands[1]={124,0,1,.85,LJEQ_BELL,0};
    current.bands[2]={130,-1,1,.85,LJEQ_BELL,1};
    RoomCorrection correction{};
    const auto propose=[&]{return room_correction(source,mic,current,48000,correction);};
    check(propose()==RoomResult::balanced);
    for(auto& row:mic.power)row[2]*=4;
    check(propose()==RoomResult::ok&&correction.count==1);
    check(correction.cuts[0].hz==125&&correction.cuts[0].gain_db==-2.5&&correction.cuts[0].q==2.8);
    check(correction.settings.preamp_db==-3&&correction.settings.count==current.count);
    for(unsigned i=0;i<3;++i){
        const auto* unchanged=find_band(correction.settings,current.bands[i].hz);
        check(unchanged&&identical_band(*unchanged,current.bands[i]));
    }
    current.bypass=1;check(propose()==RoomResult::incompatible);current.bypass=0;
    mic.clipped=true;check(propose()==RoomResult::clipped);mic.clipped=false;
    check(room_correction(source,{},current,48000,correction)==RoomResult::weak);
    auto unrelated=mic;
    std::reverse(unrelated.power.begin(),unrelated.power.end());
    check(room_correction(source,unrelated,current,48000,correction)==RoomResult::weak);
    check(correction.count==1&&correction.cuts[0].hz==125);
    for(auto& row:mic.power){row[1]*=10;row[4]*=10;row[6]*=10;}
    check(propose()==RoomResult::ok&&correction.count==3);
    for(const auto& b:correction.cuts)check(b.gain_db==-3&&b.hz!=125);
    const auto initial=current;
    for(auto& b:current.bands)b={80,-.1,1,.85,LJEQ_BELL,1};
    current.count=LJEQ_MAX_BANDS;
    check(propose()==RoomResult::no_slots);
    --current.count;check(propose()==RoomResult::ok&&correction.count==1&&correction.settings.count==31);
    current=initial;

    // Synthetic PCM only. Different sample rates, packet boundaries and
    // channel counts must identify a known bass rise without audio devices.
    auto analyze=[&](unsigned hz,unsigned channels,bool boost){
        auto analyzer=std::make_unique<RoomAnalyzer>();
        check(!analyzer->start(hz,3)&&analyzer->start(hz,channels));
        std::array<float,2*509> packet{};
        for(unsigned i=0;i<hz*room_seconds;){
            const auto frames=std::min(509u,hz*room_seconds-i);
            for(unsigned n=0;n<frames;++n,++i){
                double value=0;
                for(double f:room_centres)value+=std::sin(2*std::numbers::pi*f*i/hz)*(boost&&f==125?2:1);
                const auto sample=float(value*(boost?.005:.01)*((2*i/hz)%2?1:3));
                for(unsigned c=0;c<channels;++c)packet[n*channels+c]=sample;
            }
            if(!analyzer->push(std::span(packet).first(frames*channels)))throw std::runtime_error("PCM analysis");
        }
        check(analyzer->done()&&!analyzer->powers().clipped);
        return analyzer->powers();
    };
    source=analyze(48000,2,false);mic=analyze(44100,1,true);
    check(propose()==RoomResult::ok&&correction.count==1&&correction.cuts[0].hz==125);
    check(correction.cuts[0].gain_db< -2&&correction.cuts[0].gain_db>=-3);

    std::cout<<"OK: "<<checks<<" calibration import checks\n";
    return 0;
}catch(const std::exception& e){
    std::cerr<<e.what()<<'\n';return 1;
}
