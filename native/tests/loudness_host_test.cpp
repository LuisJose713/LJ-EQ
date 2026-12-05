#include <ljeq/direct_effect.hpp>
#include <ljeq/loudness_tap.hpp>
#include <iostream>
#include <memory>
#include <numbers>
#include <stdexcept>
#include <vector>
using namespace ljeq;
void check(bool b){if(!b)throw std::runtime_error("loudness host regression");}
int main(){
    ljeq_settings_v1 s{};check(ljeq_defaults(&s,sizeof(s))==LJEQ_OK);
    for(unsigned ch:{1u,2u}){
        DirectEffect e;check(e.lock(48000,ch,8192,s)==LJEQ_OK);ljeq_loudness_v1 m{};
        check(e.loudness_poll(m)==LJEQ_INVALID&&e.configure_loudness(2)==LJEQ_INVALID&&e.configure_loudness(1)==LJEQ_OK);
        check(e.loudness_poll(m)==LJEQ_BUSY&&e.configure_spectrum(1024)==LJEQ_OK);
        auto ref=std::make_unique<Loudness>();check(ref->configure(48000,ch));
        std::vector<float> x(480*ch),y(x.size());
        for(unsigned b=0;b<400;++b){for(unsigned i=0;i<480;++i)for(unsigned c=0;c<ch;++c)x[i*ch+c]=.1f*std::sin(2*std::numbers::pi*997*(480*b+i)/48000.);
            check(e.process(x,y,480).status==LJEQ_OK&&x==y&&ref->push(y));check(e.loudness_poll(m)==LJEQ_OK&&m.end_frame==480ull*(b+1)&&m.dropped_frames==0);}
        auto r=ref->read();auto g=ref->read_integrated();auto a=ref->read_range();check(m.flags==15&&m.momentary==r.momentary&&m.short_term==r.short_term&&m.integrated==g.lufs&&m.range==a.range);
        check(e.loudness_poll(m)==LJEQ_BUSY&&m.flags==15);
        check(e.reset()==LJEQ_OK&&e.loudness_poll(m)==LJEQ_BUSY);
        // Overflow analysis queue while audio continues; I/LRA invalid until reset.
        x.resize(8192*ch);y.resize(x.size());std::fill(x.begin(),x.end(),.1f);
        for(unsigned b=0;b<5;++b)check(e.process(x,y,8192).status==LJEQ_OK&&x==y);
        check(e.loudness_poll(m)==LJEQ_OK&&(m.flags&LJEQ_LOUD_LOSS)&&!(m.flags&(LJEQ_LOUD_I_READY|LJEQ_LOUD_R_READY))&&m.dropped_frames==8192&&m.end_frame==32768&&m.gaps==0);
        check(e.process(x,y,8192).status==LJEQ_OK&&e.loudness_poll(m)==LJEQ_OK&&m.gaps==1&&m.end_frame==49152&&!(m.flags&LJEQ_LOUD_M_READY));
        for(unsigned b=0;b<20;++b)check(e.process(x,y,8192).status==LJEQ_OK&&e.loudness_poll(m)==LJEQ_OK);
        check((m.flags&3)==3&&!(m.flags&12)&&m.dropped_frames==8192);
        check(e.configure_loudness(1)==LJEQ_OK&&e.loudness_poll(m)==LJEQ_BUSY&&e.process(x,y,8192).status==LJEQ_OK&&e.loudness_poll(m)==LJEQ_OK&&m.dropped_frames==0&&m.end_frame==8192);
        check(e.configure_loudness(0)==LJEQ_OK&&e.loudness_poll(m)==LJEQ_INVALID);
    }
    std::cout<<"OK: live M/S/I/LRA match worker reference, unchanged PCM, gap recovery, loss latch and reset, mono/stereo\n";
}
