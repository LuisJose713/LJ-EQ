#include <ljeq/music_presets.hpp>
#include <array>
#include <cmath>
#include <complex>
#include <iostream>
#include <memory>
#include <stdexcept>

namespace {
constexpr unsigned rate=48000,frames=240;
constexpr std::array<double,3> tones{100,1000,8000};
using Levels=std::array<double,tones.size()>;

void check(bool ok,const char* why){if(!ok)throw std::runtime_error(why);}

auto engine_for(const ljeq_settings_v1& settings){
    ljeq_engine* engine=nullptr;
    check(ljeq_create(rate,2,&settings,&engine)==LJEQ_OK,"create stereo engine");
    std::unique_ptr<ljeq_engine,decltype(&ljeq_destroy)> owned(engine,ljeq_destroy);
    check(ljeq_configure_limiter(engine,1,-1,100)==LJEQ_OK,"configure live limiter");
    return owned;
}

std::array<float,frames*2> input_block(unsigned start){
    std::array<float,frames*2> pcm{};
    for(unsigned i=0;i<frames;++i){
        double sample=0;
        for(double hz:tones)sample+=.03*std::sin(2*std::numbers::pi*hz*(start+i)/rate);
        pcm[2*i]=static_cast<float>(sample);
        pcm[2*i+1]=-.5f*pcm[2*i];
    }
    return pcm;
}

Levels measure(ljeq_engine* engine){
    std::array<std::complex<double>,tones.size()> amplitude{};
    // Settle the filters, then measure an integer number of periods of every tone.
    constexpr unsigned settle=40,blocks=40;
    for(unsigned n=0;n<settle+blocks;++n){
        const unsigned start=n*frames;
        auto pcm=input_block(start);
        check(ljeq_process(engine,pcm.data(),frames)==LJEQ_OK,"process multitone");
        if(n<settle)continue;
        for(unsigned i=0;i<frames;++i){
            check(std::abs(pcm[2*i+1]+.5f*pcm[2*i])<1e-7,"both channels follow the edits");
            for(unsigned k=0;k<tones.size();++k)
                amplitude[k]+=double(pcm[2*i])*std::polar(1.,-2*std::numbers::pi*tones[k]*(start+i)/rate);
        }
    }
    Levels result{};
    for(unsigned k=0;k<tones.size();++k)result[k]=20*std::log10(2*std::abs(amplitude[k])/(blocks*frames*.03));
    return result;
}
void all_bands_pcm(){
    for(unsigned fs:{44100u,48000u,96000u,192000u}){
        ljeq_settings_v1 initial{};
        check(ljeq_defaults(&initial,sizeof(initial))==LJEQ_OK,"sixteen defaults");
        ljeq::EditorModel model;
        check(model.bind(fs,initial)&&model.new_flat_layout(16),"sixteen layout");
        const auto flat=model.draft();
        ljeq_engine* raw=nullptr;
        check(ljeq_create(fs,2,&flat,&raw)==LJEQ_OK,"sixteen engine");
        std::unique_ptr<ljeq_engine,decltype(&ljeq_destroy)> engine(raw,ljeq_destroy);
        for(unsigned band=0;band<flat.count;++band){
            const auto& centre=flat.bands[band];
            const double hz=band==0?20.:band==15?20000.:5.*std::round(centre.hz/5.);
            for(double gain:{-24.,-9.,6.,24.}){
                auto edit=flat;edit.bands[band].gain_db=gain;
                check(model.edit(edit)&&model.flush(engine.get())==LJEQ_OK,"submit isolated band while streaming");
                ljeq::Prepared expected{};
                check(ljeq::EditorModel::coefficients(edit,fs,expected),"expected biquad");
                const auto& c=expected.stages[band];
                const auto z=std::polar(1.,-2*std::numbers::pi*hz/fs);
                const double target=20*std::log10(std::abs((c.b0+c.b1*z+c.b2*z*z)/(1.+c.a1*z+c.a2*z*z)));
                std::complex<double> amplitude{};
                const unsigned settle=fs/2,measure_frames=fs/5,end=settle+measure_frames;
                std::array<float,512> pcm{};
                for(unsigned start=0;start<end;){
                    const auto n=std::min(256u,end-start);
                    for(unsigned i=0;i<n;++i){
                        pcm[2*i]=float(.01*std::sin(2*std::numbers::pi*hz*(start+i)/fs));
                        pcm[2*i+1]=-.5f*pcm[2*i];
                    }
                    check(ljeq_process(engine.get(),pcm.data(),n)==LJEQ_OK,"stream manual band edit");
                    for(unsigned i=0;i<n;++i)if(start+i>=settle){
                        check(std::abs(pcm[2*i+1]+.5f*pcm[2*i])<1e-6,"stereo parity");
                        amplitude+=double(pcm[2*i])*std::polar(1.,-2*std::numbers::pi*hz*(start+i)/fs);
                    }
                    start+=n;
                }
                const auto measured=20*std::log10(2*std::abs(amplitude)/(measure_frames*.01));
                check(std::abs(measured-target)<.04&&std::abs(measured)>1.,"manual gain changes actual PCM");
            }
        }
        std::cout<<"All sixteen bands: measured boosts and cuts at "<<fs<<" Hz.\n";
    }
}
}

int main(){
    ljeq_settings_v1 initial{};
    check(ljeq_defaults(&initial,sizeof(initial))==LJEQ_OK,"defaults");
    ljeq::EditorModel editor;
    check(editor.bind(rate,initial),"bind editor");
    auto live=engine_for(initial);
    auto single=initial;
    single.bands[3].hz=1000;
    single.bands[3].gain_db=6;
    check(editor.edit(single)&&editor.flush(live.get())==LJEQ_OK,"submit one band");
    const auto isolated=measure(live.get());
    check(std::abs(isolated[1]-6)<.01&&std::abs(isolated[0])<.15&&std::abs(isolated[2])<.15,"local bell response");

    check(ljeq::apply_music_preset(editor,2)&&editor.flush(live.get())==LJEQ_OK,"select Metal");
    const auto preset=editor.draft();
    const auto before=measure(live.get());
    auto expected=preset;
    expected.bands[1].gain_db=-8;
    expected.bands[3].hz=1000;
    expected.bands[3].gain_db=6;
    expected.bands[6].gain_db=-5;
    for(int move=0;move<=24;++move){
        auto edit=editor.draft();
        if(move==0)edit.bands[1].gain_db=-8;
        else if(move==1)edit.bands[6].gain_db=-5;
        else{
            edit.bands[3].hz=760+10*move;
            edit.bands[3].gain_db=-6+.5*move;
        }
        check(editor.edit(edit)&&editor.flush(live.get())==LJEQ_OK,"submit during playback");
        auto pcm=input_block(move*frames);
        check(ljeq_process(live.get(),pcm.data(),frames)==LJEQ_OK,"process during drag");
    }
    const auto after=measure(live.get());
    auto reference=engine_for(expected);
    const auto loaded=measure(reference.get());
    for(unsigned k=0;k<tones.size();++k)
        check(std::abs(after[k]-loaded[k])<.01,"manual edits match the entire loaded curve");
    check(after[0]<before[0]-4&&after[1]>before[1]+3&&after[2]<before[2]-3,"three distinct audible changes");
    std::cout<<"1 kHz bell: "<<isolated[1]<<" dB. Rapid manual edits vs loaded settings at 100 Hz, 1 kHz, 8 kHz (dB):";
    for(unsigned k=0;k<tones.size();++k)std::cout<<' '<<after[k]-loaded[k];
    std::cout<<'\n';
    all_bands_pcm();
}
