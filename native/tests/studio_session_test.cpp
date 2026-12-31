#include <ljeq/studio_session.hpp>
#include <ljeq/input_analysis.hpp>
#include <memory>
#include <chrono>
#include <cmath>
#include <numbers>
#include <iostream>
#include <stdexcept>
#include <string>
#include <vector>
#include <source_location>
using namespace ljeq;
void check(bool b,std::source_location loc=std::source_location::current()){if(!b)throw std::runtime_error("studio session regression at line "+std::to_string(loc.line()));}
int main(){
    StudioSession session;ljeq_settings_v1 s{};check(ljeq_defaults(&s,sizeof(s))==LJEQ_OK);
    check(!session.read().running&&session.submit(s)==LJEQ_INVALID);
    check(session.start(48000,3,4800,s)==LJEQ_INVALID&&!session.running());
    check(session.start(48000,2,4800,s)==LJEQ_OK&&session.start(48000,2,4800,s)==LJEQ_BUSY);
    std::vector<float> x(9600),y(x.size());
    for(unsigned b=0;b<40;++b){
        for(unsigned i=0;i<4800;++i)x[2*i]=x[2*i+1]=.1f*std::sin(2*std::numbers::pi*997*(4800*b+i)/48000.);
        check(session.process(x,y,4800).status==LJEQ_OK&&x==y);
        const uint64_t end=uint64_t(b+1)*4800;
        const auto deadline=std::chrono::steady_clock::now()+std::chrono::seconds(5);
        while(session.read().analysis.loudness.end_frame!=end){check(std::chrono::steady_clock::now()<deadline);std::this_thread::sleep_for(std::chrono::milliseconds(1));}
    }
    auto r=session.read();check(r.running&&r.meter_status==LJEQ_OK&&r.meter.audio.audio.frames==192000&&r.analysis.loudness.flags==15&&std::abs(r.analysis.loudness.integrated+20)<.2&&r.analysis.loudness.dropped_frames==0);
    s.preamp_db=-6;check(session.submit(s)==LJEQ_OK);
    for(unsigned i=0;i<5;++i)check(session.process(x,y,4800).status==LJEQ_OK);
    r=session.read();check(r.meter.audio.audio.peak_l<.051&&r.meter.audio.audio.peak_l>.049);
    session.stop();session.stop();check(!session.read().running&&session.read().analysis.spectra==0&&session.process(x,y,4800).status==LJEQ_INVALID);
    check(session.start(48000,2,4800,s)==LJEQ_OK);r=session.read();check(r.running&&r.analysis.loudness_updates==0);session.stop();
    AdvancedProfile p{};p.first=s;p.first.preamp_db=0;p.dynamic[0]=default_dynamic_band(1000,4);
    for(unsigned i=0;i<4800;++i)x[2*i]=x[2*i+1]=float(.1*std::sin(2*std::numbers::pi*1000*i/48000.));
    p.dynamic[0].enabled=1;p.dynamic[0].threshold_db=-40;p.dynamic[0].range_db=-12;
    check(session.start(48000,2,4800,p)==LJEQ_OK);
    for(unsigned i=0;i<20;++i)check(session.process(x,y,4800).status==LJEQ_OK);
    double before=0,after=0;for(unsigned i=0;i<x.size();++i){before+=double(x[i])*x[i];after+=double(y[i])*y[i];}
    check(std::abs(10*std::log10(after/before)+12)<.1);
    p.dynamic={};check(session.submit(p)==LJEQ_OK);
    for(unsigned i=0;i<10;++i)check(session.process(x,y,4800).status==LJEQ_OK);
    check(x==y);
    session.stop();
    s.preamp_db=0;
    check(session.start(48000,2,4800,s)==LJEQ_OK);
    for(unsigned i=0;i<4800;++i)x[2*i]=x[2*i+1]=(i%4<2?.84f:-.84f);
    check(session.process(x,y,4800).status==LJEQ_OK);
    std::fill(x.begin(),x.end(),0.f);
    for(int i=0;i<3;++i)check(session.process(x,y,4800).status==LJEQ_OK);
    r=session.read();
    check(r.valid_peak()&&r.true_peak>1.16f&&r.true_peak<1.28f&&r.meter.audio.audio.peak_l==0);
    session.reset_peak();
    check(session.process(x,y,4800).status==LJEQ_OK&&session.read().true_peak==0);
    r.analysis.loudness_status=LJEQ_OK;r.analysis.loudness.flags=LJEQ_LOUD_I_READY|LJEQ_LOUD_M_READY|LJEQ_LOUD_LOSS;
    check(!r.loudness_ready(LJEQ_LOUD_I_READY)&&r.loudness_ready(LJEQ_LOUD_M_READY));
    session.stop();
    const auto input=std::make_unique<InputAnalysis>();
    check(input->start(48000));
    std::vector<float> block(960);
    for(unsigned i=0;i<480;++i)block[2*i]=float(.5*std::sin(2*std::numbers::pi*64*i/2048));
    input->push(block,false);
    check(input->read().meter.audio.audio.peak_l==.5f&&input->read().analysis.spectra==0);
    for(unsigned n=0;n<5;++n)input->push(block,true);
    const auto& measured=input->read();
    check(measured.analysis.spectra==1&&measured.analysis.spectrum.end_frame==2880&&measured.analysis.spectrum.bins==1025);
    check(std::abs(measured.analysis.spectrum.left[64]-.5)<.0001&&measured.analysis.spectrum.right[64]==0);
    check(input->read().analysis.spectra==1&&!input->read().valid_peak()&&!input->read().analysis.loudness_updates);
    input->push(block,true,true);check(input->read().analysis.spectrum_status==LJEQ_BUSY);
    input->push(block,false);check(input->read().analysis.spectra==1);
    // Fixed work, no hardware timing threshold. 10 s at 48 kHz in 10 ms packets.
    for(const bool trace:{false,true}){
        const auto begin=std::chrono::steady_clock::now();
        for(unsigned n=0;n<1000;++n){
            input->push(block,trace);
            if(n%5==4)check(input->read().running);
        }
        const auto ms=std::chrono::duration<double,std::milli>(std::chrono::steady_clock::now()-begin).count();
        std::cout<<"IN 48 kHz / 10 s, FFT "<<trace<<": "<<ms<<" ms, "<<input->read().analysis.spectra-1<<" new spectra\n";
    }
    check(input->read().analysis.spectra==201);
    std::cout<<"OK: offline session, 192000 PCM frames, actual LUFS, live preamp, stop/restart\n";
}
