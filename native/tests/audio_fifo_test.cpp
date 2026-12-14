#include <ljeq/audio_fifo.hpp>
#include <array>
#include <deque>
#include <thread>
#include <stdexcept>
#include <iostream>
using namespace ljeq;
void check(bool ok){if(!ok)throw std::runtime_error("audio FIFO regression");}
// Compare bulk copies, wraps, empty/full states and exact counters against
// an independent reference for both supported channel counts.
template<std::size_t Channels> void variable_blocks(){
    AudioFifo<8,Channels> fifo;
    std::deque<float> reference;
    std::array<float,13*Channels> input{},output{};
    std::uint64_t dropped=0,missing=0;
    unsigned sequence=0;
    for(unsigned step=0;step<4096;++step){
        const std::size_t offered=(step*7+3)%14,wanted=(step*5+1)%14;
        for(std::size_t f=0;f<offered;++f){++sequence;for(std::size_t c=0;c<Channels;++c)input[f*Channels+c]=c?-float(sequence):float(sequence);}
        const auto accepted=std::min(offered,8-reference.size()/Channels);
        check(fifo.push(input.data(),offered)==accepted);
        dropped+=offered-accepted;
        for(std::size_t i=0;i<accepted*Channels;++i)reference.push_back(input[i]);
        const auto received=std::min(wanted,reference.size()/Channels);
        output.fill(-999.f);
        check(fifo.render(output.data(),wanted)==received);
        missing+=wanted-received;
        for(std::size_t i=0;i<received*Channels;++i){check(output[i]==reference.front());reference.pop_front();}
        for(std::size_t i=received*Channels;i<wanted*Channels;++i)check(output[i]==0.f);
        for(std::size_t i=wanted*Channels;i<output.size();++i)check(output[i]==-999.f);
        auto stats=fifo.stats();check(stats.dropped_frames==dropped&&stats.missing_frames==missing);
    }
}
int main(){
    variable_blocks<1>();variable_blocks<2>();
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
