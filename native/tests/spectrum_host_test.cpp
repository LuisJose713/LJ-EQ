#include <ljeq/direct_effect.hpp>
#include <array>
#include <cmath>
#include <numbers>
#include <iostream>
#include <stdexcept>
using namespace ljeq;
void check(bool ok){if(!ok)throw std::runtime_error("spectrum host regression");}
int main(){
    ljeq_settings_v1 s{};check(ljeq_defaults(&s,sizeof(s))==LJEQ_OK);
    for(unsigned rate:{44100u,48000u,96000u,192000u}){
        DirectEffect e;check(e.lock(rate,2,1024,s)==LJEQ_OK);ljeq_spectrum_v1 m{};
        check(e.spectrum_poll(m)==LJEQ_INVALID&&e.configure_spectrum(1024)==LJEQ_OK);
        check(e.configure_spectrum(3000)==LJEQ_INVALID&&e.spectrum_poll(m)==LJEQ_BUSY);
        std::array<float,2048> x{},y{};for(unsigned i=0;i<1024;++i){x[i*2]=.5f*std::sin(2*std::numbers::pi*17*i/1024);x[i*2+1]=.25f*std::cos(2*std::numbers::pi*32*i/1024);}
        check(e.process(std::span(x).first(1024),std::span(y).first(1024),512).status==LJEQ_OK&&e.spectrum_poll(m)==LJEQ_BUSY);
        check(e.process(std::span(x).subspan(1024),std::span(y).subspan(1024),512).status==LJEQ_OK&&x==y);
        check(e.spectrum_poll(m)==LJEQ_OK&&m.end_frame==1024&&m.rate==rate&&m.fft_size==1024&&m.bins==513&&m.dropped_frames==0&&m.gaps==0);
        check(std::abs(m.left[17]-.5)<1e-7&&std::abs(m.right[32]-.25)<1e-7&&m.left[4096]==0);
        check(e.spectrum_poll(m)==LJEQ_BUSY&&m.end_frame==1024);
        check(e.reset()==LJEQ_OK&&e.spectrum_poll(m)==LJEQ_BUSY&&e.process(x,y,1024).status==LJEQ_OK&&e.spectrum_poll(m)==LJEQ_OK&&m.end_frame==1024);
        check(e.configure_spectrum(0)==LJEQ_OK&&e.spectrum_poll(m)==LJEQ_INVALID&&e.process(x,y,1024).status==LJEQ_OK&&x==y);
    }
    std::cout<<"OK: optional post-DSP spectrum ABI, worker poll, fragmented PCM, unchanged audio, reset and disabled path\n";
}
