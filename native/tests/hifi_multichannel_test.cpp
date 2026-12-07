#include <ljeq/hifi_multichannel.hpp>
#include <memory>
#include <stdexcept>
#include <iostream>
using namespace ljeq::hifi;
void check(bool b){if(!b)throw std::runtime_error("Hi-Fi regression");}
int main(){
    auto e=std::make_unique<Engine>();
    for(unsigned rate:{44100u,48000u,96000u,192000u})for(unsigned m=0;m<6;++m){
        auto c=defaults(static_cast<Mode>(m));check(!e->configure(rate,c,false));check(e->configure(rate,c,true));
        check(e->channels()==c.outputs);
        std::array<float,2> in{.1f,.05f};std::array<float,6> out{};
        for(unsigned i=0;i<rate/2;++i)check(e->process(in,out,1));
        const auto [main_count,sub_count]=layouts[m];
        if(sub_count){check(std::abs(out[c.channels[sub1].slot]-.075*std::pow(10.,-.3))<.0001);if(sub_count==2)check(out[c.channels[sub2].slot]==out[c.channels[sub1].slot]);}
        else {check(out[0]==in[0]&&out[1]==in[1]);if(main_count==4)check(std::abs(out[2]-.1*std::pow(10.,-.3))<.0001);}
        auto bad=c;bad.channels[front_r].slot=bad.channels[front_l].slot;check(!e->configure(rate,bad,true));
        check(e->channels()==c.outputs);check(!e->process(in,std::span(out).first(1),1));
        check(!e->process(out,out,1));
    }
    auto c=defaults(Mode::quad_dual);c.channels[sub2].invert=true;c.channels[sub2].delay_ms=10;
    check(e->configure(48000,c,true));std::array<float,2> in{.2f,.2f};std::array<float,6> out{};
    for(unsigned i=0;i<480;++i){check(e->process(in,out,1));check(out[5]==0);}
    for(unsigned i=0;i<48000;++i)check(e->process(in,out,1));
    check(std::abs(out[4]+out[5])<.0001&&out[4]>.09);
    c=defaults(Mode::quad);check(e->configure(48000,c,true));in={16,8};check(e->process(in,out,1));
    check(std::abs(out[0])<=.891251&&std::abs(out[0]-2*out[1])<.0001);
    in={NAN,INFINITY};check(e->process(in,out,1));check(out[0]==0&&out[1]==0);
    // Verify all 96 independent filters on actual routed PCM. Each band is
    // excited at its own configured centre; the other five channels must
    // retain the flat reference, including the other subwoofer.
    auto baseline=std::make_unique<Engine>();
    auto flat=defaults(Mode::quad_dual);
    constexpr unsigned rate=48000;
    std::array<float,6> reference{};
    for(unsigned role=0;role<6;++role)for(unsigned band=0;band<16;++band){
        auto edited=flat;
        const double hz=role>=sub1?40.+band*6:300.+band*120;
        auto& b=edited.channels[role].eq.bands[band];b.hz=hz;b.gain=-6;
        check(e->configure(rate,edited,true)&&baseline->configure(rate,flat,true));
        std::array<double,6> sum{},ref{};
        for(unsigned i=0;i<24000;++i){
            const float sample=.02f*std::sin(2*std::numbers::pi*hz*i/rate);
            in={sample,sample};check(e->process(in,out,1)&&baseline->process(in,reference,1));
            if(i>=16000)for(unsigned ch=0;ch<6;++ch){sum[ch]+=double(out[ch])*out[ch];ref[ch]+=double(reference[ch])*reference[ch];}
        }
        for(unsigned ch=0;ch<6;++ch){
            check(ref[ch]>0);
            check(std::abs(10*std::log10(sum[ch]/ref[ch])-(ch==flat.channels[role].slot?-6.:0.))<.12);
        }
    }
    auto bad=flat;bad.channels[sub2].eq.bands[15].q=-1;
    check(!e->configure(rate,bad,true)&&e->channels()==6);
    bad=flat;bad.channels[front_l].eq.count=15;check(!e->configure(rate,bad,true));
    // Live snapshots preserve unrelated output state, reject invalid or old
    // revisions, and only acknowledge after crossfade and output delay.
    auto live=flat;live.channels[front_l].delay_ms=10;
    check(e->configure(rate,live,true));
    std::array<ljeq::Settings,6> edits{};
    for(unsigned i=0;i<6;++i)edits[i]=live.channels[i].eq;
    in={.1f,.05f};
    for(unsigned i=0;i<24000;++i)check(e->process(in,out,1));
    edits[front_l].preamp=-6;
    check(e->submit_eq(edits,1)&&!e->submit_eq(edits,1));
    check(e->process(in,out,0)&&e->processed_revision()==0);
    for(unsigned i=0;i<7200;++i){check(e->process(in,out,1));check(e->processed_revision()==0);}
    for(unsigned i=0;i<481;++i)check(e->process(in,out,1));
    check(e->processed_revision()==1);
    for(uint64_t rev=2;rev<=501;++rev){edits[sub2].preamp=rev==501?-12:-3;check(e->submit_eq(edits,rev));}
    auto rejected=edits;rejected[sub2].bands[15].q=0;check(!e->submit_eq(rejected,502));
    for(unsigned i=0;i<24000;++i){check(e->process(in,out,1));for(float v:out)check(std::isfinite(v));}
    check(e->processed_revision()==501);
    check(std::abs(out[5]/out[4]-std::pow(10.,-.6))<.0001);
    check(!e->submit_eq(edits,500));
    check(e->configure(rate,flat,true)&&e->processed_revision()==0);
    // Verify actual crossover magnitude and phase reconstruction.
    for(unsigned fs:{44100u,48000u,96000u,192000u})for(unsigned slope:{24u,48u}){
        HiFiCrossover cross;check(cross.configure(fs,80,slope));
        for(double hz:{40.,80.,160.}){
            check(cross.configure(fs,80,slope));
            double a=0,b=0,total=0,ref=0;
            for(unsigned i=0;i<fs;++i){
                double x=std::sin(2*std::numbers::pi*hz*i/fs);auto s=cross.process(x,0);
                if(i>=fs/2){a+=s.bass[0]*s.bass[0];b+=s.main[0]*s.main[0];total+=std::pow(s.bass[0]+s.main[0],2);ref+=x*x;}
                check(s.bass[1]==0&&s.main[1]==0);
            }
            check(std::abs(10*std::log10(total/ref))<.03);
            if(hz==80)check(std::abs(10*std::log10(a/ref)+6.0206)<.03&&std::abs(10*std::log10(b/ref)+6.0206)<.03);
            if(hz==160)check(10*std::log10(a/ref)<(slope==24?-24.:-48.));
            if(hz==40)check(10*std::log10(b/ref)<(slope==24?-24.:-48.));
        }
        check(!cross.configure(fs,80,12));
    }
    auto aligned=defaults(Mode::quad_dual);
    check(align_distances(aligned,{2,3,4,5,6,7}));
    check(std::abs(aligned.channels[0].delay_ms-5000./343.)<1e-8&&aligned.channels[5].delay_ms==0);
    auto prior=aligned;check(!align_distances(aligned,{NAN,3,4,5,6,7}));
    check(aligned.channels[0].delay_ms==prior.channels[0].delay_ms);
    aligned.crossover_slope=48;check(e->configure(rate,aligned,true));
    MeterReading meter{};check(!e->read_meter(meter));
    in={.1f,.05f};
    for(unsigned i=0;i<24000;++i)check(e->process(in,out,1));
    check(e->read_meter(meter)&&meter.outputs==6&&meter.frames==24000);
    for(unsigned i=0;i<6;++i)check(std::abs(meter.peak[i]-std::abs(out[i]))<1e-6&&std::abs(meter.rms[i]-std::abs(out[i]))<1e-6);
    aligned.crossover_slope=12;check(!e->configure(rate,aligned,true)&&e->channels()==6);
    check(e->configure(rate,defaults(Mode::stereo),true)&&!e->read_meter(meter));
    std::cout<<"OK: six Hi-Fi layouts, four sample rates, explicit mapping, dual sub delay/polarity and peak protection\n";
}
