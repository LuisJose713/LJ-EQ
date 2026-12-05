#include <ljeq/audio_fifo.hpp>
#include <array>
#include <thread>
#include <stdexcept>
#include <iostream>
using namespace ljeq;
void check(bool ok){if(!ok)throw std::runtime_error("audio FIFO regression");}
int main(){
    AudioFifo<4> q;float input[]={1,-1,2,-2,3,-3,4,-4,5,-5};float out[12]{};
    check(q.push(input,5)==4);check(q.stats().dropped_frames==1);
    check(q.render(out,2)==2&&out[0]==1&&out[3]==-2);
    check(q.push(input+8,1)==1);check(q.render(out,5)==3);
    check(out[0]==3&&out[1]==-3&&out[4]==5&&out[5]==-5&&out[6]==0&&out[9]==0);
    check(q.stats().missing_frames==2);check(q.render(out,1)==0&&out[0]==0&&out[1]==0);
    check(q.push(nullptr,10)==0&&q.render(nullptr,10)==0);
    AudioFifo<8,1> mono;check(mono.push(input,5)==5&&mono.render(out,5)==5&&out[4]==3);
    AudioFifo<256> threaded;constexpr unsigned count=200000;bool ordered=true;
    std::thread producer([&]{for(unsigned i=1;i<=count;++i){float p[]={float(i),-float(i)};while(threaded.push(p,1)==0)std::this_thread::yield();}});
    for(unsigned i=1;i<=count;++i){float p[2];while(threaded.render(p,1)==0)std::this_thread::yield();ordered=ordered&&p[0]==float(i)&&p[1]==-float(i);}
    producer.join();check(ordered);
    std::cout<<"OK: bounded PCM FIFO, wraparound, mono/stereo, overflow, silence on underrun, 200000 ordered threaded frames\n";
}
