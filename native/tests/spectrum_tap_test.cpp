#include <ljeq/spectrum_tap.hpp>
#include <iostream>
#include <memory>
#include <stdexcept>
#include <thread>
#include <vector>
using namespace ljeq;
void check(bool ok){if(!ok)throw std::runtime_error("spectrum tap regression");}
int main(){
    auto t=std::make_unique<SpectrumTap>();auto out=std::make_unique<SpectrumTap::Result>();
    check(!t->push({},0)&&!t->poll(*out)&&!t->discard_pending());check(t->configure(48000,1024,2));
    std::vector<float> pcm(8192*2,.25f);for(unsigned i=0;i<8192;++i)pcm[i*2+1]=-.5f;
    check(t->push(pcm,17)&&!t->poll(*out));check(t->push(std::span(pcm).subspan(34),1007)&&t->poll(*out));
    check(out->end_frame==1024&&out->dropped==0&&out->gaps==0&&std::abs(out->spectrum.left[0]-.25)<1e-7&&std::abs(out->spectrum.right[0]-.5)<1e-7);
    check(t->configure(48000,1024,2));
    // Leave a partial window in the queue before a dropped region.
    check(t->push(pcm,17)&&t->poll(*out)==false);
    for(int i=0;i<4;++i)check(t->push(pcm,8192));check(t->push(pcm,111));
    for(unsigned i=1;i<=32;++i){check(t->poll(*out)&&out->end_frame==i*1024&&out->dropped==111);}
    check(!t->poll(*out));std::fill(pcm.begin(),pcm.end(),.75f);
    check(t->push(pcm,1024)&&t->poll(*out));check(out->end_frame==17+32768+111+1024&&out->gaps==1&&std::abs(out->spectrum.left[0]-.75)<1e-7);
    // Hiding is intentional. It must not erase prior losses, nor count as
    // another one. Discard even if only an incomplete window remains.
    check(t->push(pcm,512)&&!t->poll(*out)&&t->discard_pending());
    for(unsigned i=0;i<8;++i)check(t->push(pcm,8192)&&t->discard_pending());
    check(t->push(pcm,512)&&!t->poll(*out)&&t->push(pcm,512)&&t->poll(*out));
    check(out->end_frame==17+32768+111+1024+512+65536+1024&&out->dropped==111&&out->gaps==1);
    // Intentional analysis suspension is not a queue overflow. It must
    // discard partial pre-suspension windows and retain the audio clock.
    check(t->configure(48000,1024,2));
    check(t->push(pcm,17)&&!t->poll(*out));
    t->skip(48000);
    std::fill(pcm.begin(),pcm.end(),.125f);
    check(t->push(pcm,1024)&&t->poll(*out));
    check(out->end_frame==17+48000+1024&&out->gaps==1&&out->dropped==0);
    check(std::abs(out->spectrum.left[0]-.125)<1e-7);
    // Newest-display path: multiple completed windows, partial tail,
    // gap invalidation and overflow accounting without extra FFTs.
    check(t->configure(192000,1024,2));
    for(unsigned j=1;j<=4;++j){
        std::fill(pcm.begin(),pcm.end(),.125f*j);check(t->push(pcm,1024));
    }
    std::fill(pcm.begin(),pcm.end(),.75f);
    check(t->push(pcm,17)&&t->poll_latest(*out));
    check(out->end_frame==4096&&out->gaps==0&&out->dropped==0&&std::abs(out->spectrum.left[0]-.5)<1e-7);
    check(t->push(pcm,1007)&&t->poll_latest(*out)&&out->end_frame==5120);
    check(std::abs(out->spectrum.left[0]-.75)<1e-7&&!t->poll_latest(*out));
    check(t->configure(48000,1024,2));
    check(t->push(pcm,1024));t->skip(100);check(t->push(pcm,17));
    check(!t->poll_latest(*out)); // old completed window must not survive gap
    check(t->push(pcm,1007)&&t->poll_latest(*out)&&out->end_frame==2148&&out->gaps==1&&out->dropped==0);
    check(t->configure(48000,1024,2));
    for(unsigned j=0;j<4;++j){check(t->push(pcm,8192));}
    check(t->push(pcm,111)&&t->poll_latest(*out)&&out->end_frame==32768&&out->dropped==111);
    check(t->push(pcm,1024)&&t->poll_latest(*out)&&out->end_frame==33903&&out->gaps==1);
    check(t->configure(96000,1024,1));
    constexpr unsigned blocks=1000;std::atomic<bool> done{false},valid{true};
    std::thread producer([&]{std::array<float,1024> x{};x.fill(.125f);for(unsigned i=0;i<blocks;++i){if(!t->push(x,1024))valid=false;if(i%7==0)std::this_thread::yield();}done.store(true);});
    std::uint64_t last=0;unsigned seen=0;auto consume=[&]{if(!t->poll(*out))return false;if(!(out->end_frame>last&&out->end_frame<=blocks*1024ull&&out->spectrum.left==out->spectrum.right&&std::abs(out->spectrum.left[0]-.125)<1e-7))valid=false;last=out->end_frame;++seen;return true;};
    while(!done.load()){if(!consume())std::this_thread::yield();}producer.join();while(consume()){}check(valid&&seen>0);
    std::cout<<"OK: fragmented windows, overflow gap isolation, ring wrap, stereo/mono and concurrent producer/consumer\n";
}
