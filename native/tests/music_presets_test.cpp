#include <ljeq/music_presets.hpp>
#include <ljeq/direct_effect.hpp>
#include <algorithm>
#include <array>
#include <cmath>
#include <iostream>
#include <numbers>
#include <stdexcept>
using namespace ljeq;
void check(bool ok){if(!ok)throw std::runtime_error("music preset regression");}

// Medir el tono en la salida del motor, sin reutilizar el cálculo de la curva.
// Tras el transitorio, ajustamos seno y coseno para admitir ciclos no enteros.
double measured_gain(DirectEffect& effect,unsigned rate,double hz){
    constexpr unsigned block=512;
    constexpr double amplitude=0.025;
    const auto omega=2*std::numbers::pi*hz/rate;
    const unsigned settle=rate/2,frames=settle+rate/4;
    std::array<float,2*block> in{},out{};
    double xx=0,yy=0,xy=0,xv=0,yv=0;
    for(unsigned pos=0;pos<frames;pos+=block){
        const auto count=std::min(block,frames-pos);
        for(unsigned j=0;j<count;++j)
            in[2*j]=static_cast<float>(amplitude*std::sin(omega*(pos+j)));
        check(effect.process(in,out,count).status==LJEQ_OK);
        for(unsigned j=0;j<count;++j){
            check(std::isfinite(out[2*j])&&out[2*j+1]==0);
            if(pos+j<settle)continue;
            const double x=std::sin(omega*(pos+j)),y=std::cos(omega*(pos+j)),v=out[2*j];
            xx+=x*x;yy+=y*y;xy+=x*y;xv+=x*v;yv+=y*v;
        }
    }
    const auto det=xx*yy-xy*xy;
    check(det>0);
    const double a=(xv*yy-yv*xy)/det,b=(yv*xx-xv*xy)/det;
    return 20*std::log10(std::hypot(a,b)/amplitude);
}

void verify_rendered_curves(){
    unsigned tones=0;
    double worst=0;
    EditorCurveCache cache;
    for(unsigned rate:{44100u,48000u,96000u,192000u}){
        ljeq_settings_v1 s{};
        check(ljeq_defaults(&s,sizeof(s))==LJEQ_OK);
        EditorModel model;
        check(model.bind(rate,s)&&model.new_flat_layout(LJEQ_MAX_BANDS));
        for(unsigned preset:{1u,2u,5u}){ // Rock, Metal y Jazz
            check(apply_music_preset(model,preset));
            std::array<double,601> curve{},phase{};
            check(model.curve(curve,phase,&cache));
            DirectEffect effect;
            check(effect.lock(rate,2,512,model.draft())==LJEQ_OK);
            for(unsigned i=0;i<=600;i+=30){
                const double hz=20*std::pow(1000.,i/600.);
                const auto db=measured_gain(effect,rate,hz);
                const auto error=std::abs(db-curve[i]);
                if(!std::isfinite(error)||error>0.001){
                    std::cerr<<"preset "<<preset<<", "<<rate<<" Hz, tono "<<hz
                             <<" Hz, curva "<<curve[i]<<" dB, salida "<<db<<" dB\n";
                    throw std::runtime_error("curve vs rendered PCM");
                }
                worst=std::max(worst,error);
                ++tones;
            }
        }
    }
    std::cout<<"OK: "<<tones<<" tonos, error maximo "<<worst<<" dB\n";
}

int main(){
    verify_rendered_curves();
    unsigned cases=0;
    for(unsigned rate:{44100u,48000u,96000u,192000u})for(unsigned n=5;n<=LJEQ_MAX_BANDS;++n){
        ljeq_settings_v1 s{};check(ljeq_defaults(&s,sizeof(s))==LJEQ_OK);s.mode=LJEQ_SWAP;s.balance=10;s.width=120;
        EditorModel model;check(model.bind(rate,s)&&model.new_flat_layout(n));
        for(unsigned p=0;p<music_presets.size();++p){
            check(apply_music_preset(model,p));const auto& v=model.draft();check(v.count==n&&v.mode==LJEQ_SWAP&&v.balance==10&&v.width==120);
            check(v.preamp_db>=-24&&v.preamp_db<=0);std::array<double,601> curve{};check(model.curve(curve));
            for(double d:curve)check(std::isfinite(d));
            if(p){
                check(*std::max_element(curve.begin(),curve.end())<=-.999);
                if(rate==48000&&(n==12||n==31)){
                    auto active=v;active.preamp_db=0;
                    Headroom reference{};
                    check(estimate_headroom(active,rate,reference)&&!reference.limited);
                    check(std::abs(v.preamp_db-reference.preamp_db)<.001);
                    // A disabled EQ must be safe to re-enable, with routing intact.
                    active.bypass=1;
                    EditorModel muted;
                    check(muted.bind(rate,active)&&apply_music_preset(muted,p));
                    check(muted.draft().bypass&&muted.draft().preamp_db==v.preamp_db);
                }
            }
            for(unsigned i=0;i<n;++i){check(v.bands[i].enabled&&v.bands[i].gain_db>=-12&&v.bands[i].gain_db<=12);if(i)check(v.bands[i].hz>v.bands[i-1].hz);if(n==5)check(v.bands[i].gain_db==music_presets[p].gain[i]);}
            if(p==0){check(v.preamp_db==0);for(double d:curve)check(std::abs(d)<1e-12);}++cases;
        }
        const auto before=model.draft();check(!apply_music_preset(model,99)&&model.draft().preamp_db==before.preamp_db);
    }
    std::cout<<"OK: "<<cases<<" genre/rate/layout combinations, flat response, legacy anchors and validation\n";
}
