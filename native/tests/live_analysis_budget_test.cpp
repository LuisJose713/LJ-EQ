#include <ljeq/analysis_worker.hpp>
#include <algorithm>
#include <array>
#include <chrono>
#include <cmath>
#include <iostream>
#include <stdexcept>
#include <vector>
using namespace ljeq;
void check(bool b){if(!b)throw std::runtime_error("live analysis budget regression");}
int main(){
    using Clock=std::chrono::steady_clock;
    using Seconds=std::chrono::duration<double>;
    constexpr std::array<std::array<unsigned,2>,4> cases{{{44100,256},{48000,1024},{96000,256},{192000,64}}};
    const double ceiling=std::pow(10.,-.05);
    for(auto [rate,frames]:cases){
        ljeq_settings_v1 s{};check(ljeq_defaults(&s,sizeof(s))==LJEQ_OK);s.count=LJEQ_MAX_BANDS;
        for(unsigned i=0;i<LJEQ_MAX_BANDS;++i){s.bands[i].hz=40*std::pow(400.,i/double(LJEQ_MAX_BANDS-1));s.bands[i].gain_db=i%2?6:-3;}
        DirectEffect effect;AnalysisWorker worker;
        check(effect.lock(rate,2,frames,s)==LJEQ_OK&&effect.configure_lookahead(-1,100,5)==LJEQ_OK&&effect.configure_peak_meter(1)==LJEQ_OK);
        check(effect.configure_spectrum(2048)==LJEQ_OK&&effect.configure_loudness(1)==LJEQ_OK&&worker.start(effect,true,true));
        const unsigned blocks=static_cast<unsigned>(std::ceil(3.2*rate/frames));
        const double budget=1e6*frames/rate;
        std::vector<float> x(frames*2),y(x.size());std::vector<double> elapsed;elapsed.reserve(blocks);
        unsigned late=0;bool reduced=false;
        const auto origin=Clock::now();
        for(unsigned b=0;b<blocks;++b){
            for(unsigned i=0;i<frames;++i){x[2*i]=.95f*std::sin(.13*(b*frames+i));x[2*i+1]=.7f*std::cos(.07*(b*frames+i));}
            if(b%31==0){s.bands[5].gain_db=b%2?6:-6;const auto rc=effect.submit(s);check(rc==LJEQ_OK||rc==LJEQ_BUSY);}
            const auto due=origin+std::chrono::duration_cast<Clock::duration>(Seconds(double(b)*frames/rate));
            const auto next=origin+std::chrono::duration_cast<Clock::duration>(Seconds(double(b+1)*frames/rate));
            std::this_thread::sleep_until(due);
            const auto start=Clock::now();const auto result=effect.process(x,y,frames);const auto finish=Clock::now();
            elapsed.push_back(std::chrono::duration<double,std::micro>(finish-start).count());late+=finish>next;
            check(result.status==LJEQ_OK);for(float v:y)check(std::isfinite(v)&&std::abs(v)<=ceiling+1e-7);
            ljeq_meter_v3 m{};check(effect.meter(m)==LJEQ_OK&&m.peak_flags==3&&m.audio.audio.frames==uint64_t(b+1)*frames&&m.audio.audio.clip_blocks==0);
            check(m.reconstructed_l>=m.audio.audio.peak_l&&m.reconstructed_r>=m.audio.audio.peak_r);
            reduced|=m.audio.limiter_min_gain<.99f;
        }
        const uint64_t total=uint64_t(blocks)*frames;
        // Las colas son independientes. Una pérdida en FFT no debe interrumpir
        // el último cálculo de sonoridad, ni una pérdida de LUFS cortar la FFT.
        const auto spectrum_end=total/2048*2048;
        const auto deadline=Clock::now()+std::chrono::seconds(2);
        auto a=worker.snapshot();
        while(Clock::now()<deadline){
            const bool loudness_done=a.loudness.end_frame==total||a.loudness.dropped_frames!=0;
            const bool spectrum_done=a.spectrum.end_frame==spectrum_end||a.spectrum.dropped_frames!=0;
            if(loudness_done&&spectrum_done)break;
            std::this_thread::sleep_for(std::chrono::milliseconds(2));a=worker.snapshot();
        }
        worker.stop();a=worker.snapshot();check(reduced&&a.spectra>0&&a.loudness_updates>0&&a.spectrum.fft_size==2048);
        check(a.loudness.end_frame<=total&&a.spectrum.end_frame<=total);
        if(a.loudness.dropped_frames)check((a.loudness.flags&LJEQ_LOUD_LOSS)&&!(a.loudness.flags&(LJEQ_LOUD_I_READY|LJEQ_LOUD_R_READY)));
        else check(a.loudness.end_frame==total&&(a.loudness.flags&15)==15);
        if(!a.spectrum.dropped_frames)check(a.spectra==total/2048&&a.spectrum.end_frame==spectrum_end);
        std::sort(elapsed.begin(),elapsed.end());const auto misses=std::count_if(elapsed.begin(),elapsed.end(),[&](double t){return t>budget;});
        std::cout<<rate<<" Hz / "<<frames<<" frames: blocks "<<blocks<<", budget "<<budget<<" us, p99 "<<elapsed[(elapsed.size()*99+99)/100-1]<<" us, max "<<elapsed.back()<<" us, processing misses "<<misses<<", scheduling late "<<late<<", FFT drops "<<a.spectrum.dropped_frames<<", LUFS drops "<<a.loudness.dropped_frames<<", spectra "<<a.spectra<<'\n';
    }
    // Non-RT OS, synthetic scheduled producer: not hardware or deadline certification.
}
