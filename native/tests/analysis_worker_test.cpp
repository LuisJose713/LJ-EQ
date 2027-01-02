#include <ljeq/analysis_worker.hpp>
#include <cmath>
#include <iostream>
#include <numbers>
#include <stdexcept>
#include <vector>
using namespace ljeq;
void check(bool b){if(!b)throw std::runtime_error("analysis worker regression");}
template<class F> void wait_for(F predicate){
    const auto deadline=std::chrono::steady_clock::now()+std::chrono::seconds(5);
    while(!predicate()){if(std::chrono::steady_clock::now()>deadline)throw std::runtime_error("worker timeout");std::this_thread::sleep_for(std::chrono::milliseconds(1));}
}
int main(){
    ljeq_settings_v1 s{};check(ljeq_defaults(&s,sizeof(s))==LJEQ_OK);
    DirectEffect effect;AnalysisWorker worker;
    constexpr unsigned rate=48000,frames=4800;
    check(effect.lock(rate,2,8192,s)==LJEQ_OK&&effect.configure_spectrum(1024)==LJEQ_OK&&effect.configure_loudness(1)==LJEQ_OK);
    check(!worker.start(effect,false,false)&&worker.start(effect,true,true)&&!worker.start(effect,true,true));
    std::vector<float> x(frames*2),y(x.size());
    // Concurrent worker/audio producer; paced by observations rather than wall-clock timing.
    for(unsigned block=0;block<40;++block){
        for(unsigned i=0;i<frames;++i)x[2*i]=x[2*i+1]=.1f*std::sin(2*std::numbers::pi*997*(block*frames+i)/rate);
        check(effect.process(x,y,frames).status==LJEQ_OK&&x==y);
        const uint64_t end=uint64_t(block+1)*frames;
        wait_for([&]{auto a=worker.snapshot();return a.loudness.end_frame==end&&a.spectrum.end_frame>=end/1024*1024;});
    }
    auto a=worker.snapshot();check(a.spectra==187&&a.loudness.flags==15&&a.loudness.dropped_frames==0&&a.spectrum.dropped_frames==0&&std::abs(a.loudness.integrated+20)<.2);
    worker.stop();worker.stop();check(worker.snapshot().spectra==a.spectra);
    check(effect.reset()==LJEQ_OK);check(worker.start(effect,true,true));check(worker.snapshot().spectra==0);worker.stop();
    // Deliberately starve analysis, then resume; audio stays unchanged.
    x.resize(8192*2,.1f);y.resize(x.size());
    for(unsigned i=0;i<5;++i)check(effect.process(x,y,8192).status==LJEQ_OK&&x==y);
    check(worker.start(effect,true,true));wait_for([&]{return worker.snapshot().loudness.dropped_frames==8192;});
    a=worker.snapshot();check((a.loudness.flags&LJEQ_LOUD_LOSS)&&!(a.loudness.flags&(LJEQ_LOUD_I_READY|LJEQ_LOUD_R_READY)));
    worker.stop();effect.unlock();
    check(worker.start(effect,true,true));wait_for([&]{auto v=worker.snapshot();return v.spectrum_status==LJEQ_INVALID&&v.loudness_status==LJEQ_INVALID;});worker.stop();
    // Repeated complete lifetimes for leak/invalid-access instrumentation.
    // Observe snapshots while processing; never reset a live effect.
    for(unsigned cycle=0;cycle<16;++cycle){
        check(effect.lock(rate,2,8192,s)==LJEQ_OK&&effect.configure_spectrum(1024)==LJEQ_OK&&effect.configure_loudness(1)==LJEQ_OK);
        check(worker.start(effect,true,true));
        check(effect.process(x,y,8192).status==LJEQ_OK&&x==y);
        wait_for([&]{auto v=worker.snapshot();return v.spectra==8&&v.spectrum.end_frame==8192&&v.loudness.end_frame==8192;});
        worker.stop();auto v=worker.snapshot();check(v.spectra==8&&v.spectrum.dropped_frames==0&&v.loudness.dropped_frames==0);
        effect.unlock();
    }
    std::cout<<"OK: concurrent FFT/LUFS worker, 192000 frames, 16 repeated lifetimes, restart, loss and invalid engine status\n";
}
