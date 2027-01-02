#include "playback_pipeline.hpp"
#include <ljeq/editor_model.hpp>
#include <array>
#include <cmath>
#include <iostream>
#include <stdexcept>
using namespace ljeq::macos;
void check(bool ok){if(!ok)throw std::runtime_error("macOS playback pipeline regression");}
static void check_filter_bank(ljeq_settings_v1 flat,std::span<const double> frequencies);
int main(){
    using Pipeline=PlaybackPipeline<2,1024,64,128>;
    ljeq_settings_v1 flat{};
    check(ljeq_defaults(&flat,sizeof(flat))==LJEQ_OK);
    Pipeline route;
    std::array<float,128> source{},dest{};
    source.fill(.1f);dest.fill(1);
    check(!route.render(dest,64));for(float v:dest)check(v==0);
    check(route.prepare(48000,flat)==LJEQ_OK);
    check(!route.render(dest,64)&&!route.ready());
    check(route.capture(source,64)&&route.ready());
    check(route.render(dest,64)&&dest==source);
    auto left=flat,right=flat;left.preamp_db=-6;right.preamp_db=-12;
    check(route.submit_split(LJEQ_EQ_LR,left,right,1)==LJEQ_OK);
    for(int i=0;i<300;++i)check(route.capture(source,64)&&route.render(dest,64));
    for(unsigned i=0;i<dest.size();++i)
        check(std::abs(dest[i]-.1*std::pow(10.,i%2?-.6:-.3))<.0001);
    uint64_t rev=0;check(route.processed_revision(rev)==LJEQ_OK&&rev==1);
    // Confirm latest revision survives rapid UI updates.
    for(uint64_t i=2;i<=502;++i){
        left.preamp_db=i==502?-9:-3;
        check(route.submit_split(LJEQ_EQ_LR,left,right,i)==LJEQ_OK);
    }
    for(int i=0;i<300;++i)check(route.capture(source,64)&&route.render(dest,64));
    check(route.processed_revision(rev)==LJEQ_OK&&rev==502);
    for(unsigned i=0;i<dest.size();++i)
        check(std::abs(dest[i]-.1*std::pow(10.,i%2?-.6:-.45))<.0001);
    // Device loss cannot replay stale processed samples.
    check(route.capture(source,64));route.device_lost();dest.fill(1);
    check(!route.render(dest,64)&&route.fault()==RenderFault::device_lost);
    for(float v:dest)check(v==0);
    check(!route.capture(source,64)&&route.submit(flat,503)==LJEQ_INVALID);
    Pipeline bad;check(bad.prepare(48000,flat)==LJEQ_OK);
    check(!bad.capture(std::span(source).first(1),64)&&bad.fault()==RenderFault::invalid_buffer);
    Pipeline underrun;check(underrun.prepare(48000,flat)==LJEQ_OK);
    check(underrun.capture(source,64)&&underrun.render(dest,64));
    check(!underrun.render(dest,64)&&underrun.fault()==RenderFault::underrun);
    for(float v:dest)check(v==0);
    PlaybackPipeline<1,1024,64,128> mono;
    check(mono.prepare(44100,flat)==LJEQ_OK);
    check(mono.submit_split(LJEQ_EQ_LR,left,right,1)==LJEQ_INVALID);
    check(mono.capture({},64,true)&&mono.render(std::span(dest).first(64),64));
    for(unsigned i=0;i<64;++i)check(dest[i]==0);
    // Every parametric filter must independently modify samples delivered
    // through the same capture-to-render pipeline, not merely the UI curve.
    constexpr std::array<double,16> frequencies{20,30,50,80,125,200,315,500,800,1250,2000,3150,5000,8000,12500,20000};
    check_filter_bank(flat,frequencies);
    check_filter_bank(flat,ljeq::third_octave);
    std::array<float,960> in{},out{};
    for(unsigned fs:{44100u,48000u,96000u,192000u}){
        PlaybackPipeline<2,2048,1,480> dyn;
        check(dyn.prepare(fs,flat)==LJEQ_OK);
        ljeq::DynamicBands bank{};bank.back()={sizeof(ljeq_dynamic_band_v1),1,1000,4,-40,-12,2,50};
        auto invalid=bank;invalid.back().enabled=2;
        check(dyn.configure_dynamic(invalid,fs)==LJEQ_INVALID);
        check(dyn.configure_dynamic(bank,fs)==LJEQ_OK);
        double energy=0,reference=0;
        for(unsigned block=0;block<fs/480+40;++block){
            for(unsigned f=0;f<480;++f){
                float v=float(.2*std::sin(2*3.14159265358979323846*1000*(block*480.+f)/fs));
                in[2*f]=v;in[2*f+1]=-.5f*v;
            }
            check(dyn.capture(in,480)&&dyn.render(out,480));
            if(block>=fs/480+20)for(unsigned f=0;f<480;++f){
                check(std::abs(out[2*f+1]+.5f*out[2*f])<1e-5);
                energy+=double(out[2*f])*out[2*f];reference+=double(in[2*f])*in[2*f];
            }
        }
        check(std::abs(10*std::log10(energy/reference)+12)<.1);
        check(dyn.configure_dynamic(bank,fs)==LJEQ_INVALID);
    }
    std::cout<<"OK: 16 and 31 independent filters, dynamic bank at four rates, latest revision, split stereo, mono, fail-safe faults\n";
}

static void check_filter_bank(ljeq_settings_v1 flat,std::span<const double> frequencies){
    check(frequencies.size()<=LJEQ_MAX_BANDS);
    flat.count=static_cast<uint32_t>(frequencies.size());
    for(unsigned i=0;i<flat.count;++i)flat.bands[i]={frequencies[i],0,1,.85,LJEQ_BELL,1};
    PlaybackPipeline<2,2048,1,480> bands;
    check(bands.prepare(48000,flat)==LJEQ_OK);
    std::array<float,960> in{},out{};
    uint64_t revision=0;
    for(unsigned band=0;band<flat.count;++band){
        auto l=flat,r=flat;l.bands[band].gain_db=6;r.bands[band].gain_db=-6;
        for(bool enabled:{false,true}){
            check(bands.submit_split(LJEQ_EQ_LR,enabled?l:flat,enabled?r:flat,++revision)==LJEQ_OK);
            double phase=0,energy[2]{},reference=0;
            const double step=2*3.14159265358979323846*frequencies[band]/48000.;
            for(unsigned block=0;block<200;++block){
                for(unsigned f=0;f<480;++f){
                    const float v=static_cast<float>(.1*std::sin(phase));phase+=step;
                    if(phase>=2*3.14159265358979323846)phase-=2*3.14159265358979323846;
                    in[2*f]=in[2*f+1]=v;
                }
                check(bands.capture(in,480)&&bands.render(out,480));
                if(block>=150)for(unsigned f=0;f<480;++f){
                    reference+=double(in[2*f])*in[2*f];
                    for(unsigned ch=0;ch<2;++ch)energy[ch]+=double(out[2*f+ch])*out[2*f+ch];
                }
            }
            check(reference>0);
            for(unsigned ch=0;ch<2;++ch)
                check(std::abs(10*std::log10(energy[ch]/reference)-(enabled?(ch?-6.:6.):0.))<.12);
            uint64_t delivered=0;check(bands.processed_revision(delivered)==LJEQ_OK&&delivered==revision);
        }
    }
}
