#include <memory>
#include "output_metrics.hpp"
#include <stdexcept>
#include <iostream>
#include <numbers>
using namespace ljeq::macos;
void check(bool b){if(!b)throw std::runtime_error("output metrics");}
int main(){
    auto m=std::make_unique<OutputMetrics>();
    for(unsigned fs:{44100u,48000u,96000u,192000u}){
        check(m->configure(fs));OutputMetrics::Reading r{};check(!m->poll(r));
        std::array<float,960> pcm{};uint64_t pos=0;
        for(unsigned block=0;block<fs*4/480+1;++block){
            for(unsigned i=0;i<480;++i){const float v=.1f*std::sin(2*std::numbers::pi*1000*double(pos++)/fs);pcm[2*i]=v;pcm[2*i+1]=.5f*v;}
            check(m->push(pcm,480)&&m->poll(r));
        }
        check((r.flags&15)==15&&!(r.flags&16)&&r.end_frame==pos);
        check(std::abs(r.peak_l+20)<.2&&std::abs(r.peak_r+26.0206)<.2);
        check(std::isfinite(r.integrated)&&std::abs(r.momentary-r.short_term)<.15);
        for(unsigned i=0;i<80;++i)check(m->push(pcm,480));
        check(m->poll(r)&&(r.flags&16)&&!(r.flags&12));
        check(m->push(pcm,480)&&m->poll(r)&&r.gaps==1&&!(r.flags&12));
        check(m->configure(fs));
        check(m->push(pcm,480)&&m->poll(r));
        m->skip(fs*2);
        check(!m->poll(r));
        check(m->push(pcm,480)&&m->poll(r));
        check(r.end_frame==960+fs*2&&r.gaps==1&&r.dropped==0&&!(r.flags&7));
        check((r.flags&64)&& (r.flags&8));
        for(unsigned block=0;block<fs*4/480+1;++block){check(m->push(pcm,480)&&m->poll(r));}
        check((r.flags&79)==79&&!(r.flags&16)); // valid segment, not whole session
        check(!m->configure(48001));
        check(!m->push(pcm,480)&&!m->poll(r));
        check(m->configure(fs)&&m->push(pcm,480)&&m->poll(r)&&!(r.flags&64));
    }
    std::cout<<"OK: output LUFS M/S/I, reconstructed stereo peaks, four rates and loss invalidation\n";
}
