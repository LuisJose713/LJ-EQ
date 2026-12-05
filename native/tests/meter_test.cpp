#include <ljeq/meter.hpp>
#include <thread>
#include <iostream>
#include <stdexcept>
#include <atomic>
using namespace ljeq;
void check(bool ok){if(!ok)throw std::runtime_error("native meter regression");}
int main(){
    Meter m;Meter::Snapshot s{};check(m.snapshot(s)&&s.frames==0);
    float stereo[]={.5f,-.5f,-.5f,.5f};m.publish(stereo,2,2,true);check(m.snapshot(s)&&s.peak_l==.5f&&s.peak_r==.5f&&s.rms_l==.5f&&s.rms_r==.5f&&s.correlation==-1&&s.frames==2&&s.clip_blocks==1);
    float mono[]={.25f,-.25f};m.publish(mono,2,1,false);check(m.snapshot(s)&&s.rms_l==.25f&&s.rms_r==.25f&&s.correlation==1&&s.frames==4);
    float quiet[4]{};m.publish(quiet,2,2,false);check(m.snapshot(s)&&s.correlation==0&&s.peak_l==0&&s.frames==6);
    Meter threaded;std::atomic<bool> done{false};
    std::thread writer([&]{for(int i=1;i<=50000;++i){float x[]={i%2?.25f:.5f,i%2?.25f:.5f};threaded.publish(x,1,2,false,x[0],x[0]);}done.store(true);});
    bool coherent=true;while(!done.load()){if(threaded.snapshot(s)&&s.frames){const float v=s.frames%2?.25f:.5f;coherent=coherent&&s.peak_l==v&&s.peak_r==v&&s.rms_l==v&&s.rms_r==v&&s.correlation==1&&s.min_gain==v&&s.end_gain==v;}}
    writer.join();check(coherent&&threaded.snapshot(s)&&s.frames==50000);
    std::cout<<"OK: peak, RMS, correlation, silence, clipping and coherent threaded snapshots\n";
}
