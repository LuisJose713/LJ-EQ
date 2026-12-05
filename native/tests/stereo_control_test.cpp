#include <ljeq/control.hpp>
#include <iostream>
#include <thread>
#include <stdexcept>
#include <limits>
using namespace ljeq;
void check(bool x){if(!x)throw std::runtime_error("stereo/control regression");}
int main(){
    unsigned cases=0;
    for(auto mode:{Channels::stereo,Channels::mono,Channels::left,Channels::right,Channels::swap})
      for(int balance:{-100,-50,0,50,100})for(int width:{0,50,100,125,150}){
        Settings s{};s.stereo={mode,balance,width};Prepared p{};Engine e;check(prepare(s,48000,p)&&e.reset(p,2));
        for(float l:{-1.f,.25f,1.f})for(float r:{-1.f,-.5f,1.f}){
            float x[]={l,r};check(!e.process(x,1));
            double a=l,b=r;
            if(mode==Channels::mono)a=b=(l+r)/2.;else if(mode==Channels::left)b=a;else if(mode==Channels::right)a=b;else if(mode==Channels::swap)std::swap(a,b);
            if(mode==Channels::stereo||mode==Channels::swap){double mid=(a+b)/2.,side=(a-b)/2.,w=width/100.;a=(mid+w*side)/std::max(1.,w);b=(mid-w*side)/std::max(1.,w);}
            a*=1-std::max(0,balance)/100.;b*=1-std::max(0,-balance)/100.;
            check(std::abs(x[0]-a)<1e-6&&std::abs(x[1]-b)<1e-6);
        }++cases;
    }
    Settings s{};Prepared p{};s.stereo.balance=101;check(!prepare(s,48000,p));s.stereo={};check(prepare(s,48000,p));
    ControlQueue q;for(int i=0;i<7;++i)check(q.push(p));check(!q.push(p));for(int i=0;i<7;++i)check(q.pop(p));check(!q.pop(p));
    constexpr int count=100000;std::thread producer([&]{for(int i=1;i<=count;++i){Prepared v{};v.rate=i;while(!q.push(v))std::this_thread::yield();}});
    bool order=true;for(int i=1;i<=count;++i){Prepared v{};while(!q.pop(v))std::this_thread::yield();order=order&&v.rate==i;}producer.join();check(order);
    RealtimeControl ctrl;check(prepare(s,48000,p)&&ctrl.reset(p,2));s.stereo={Channels::mono,0,100};check(prepare(s,48000,p)&&ctrl.submit(p));
    float block[1920];for(int i=0;i<960;++i){block[2*i]=.5;block[2*i+1]=-.25;}
    check(!ctrl.process(block,960));check(std::abs(block[1918]-.125)<1e-6&&std::abs(block[1919]-.125)<1e-6);
    float invalid[]={std::numeric_limits<float>::quiet_NaN(),0};check(ctrl.process(invalid,1)&&std::isfinite(invalid[0]));
    std::cout<<"OK: "<<cases<<" stereo configurations, 100000 ordered SPSC snapshots, full queue, live transition and nonfinite input\n";
}
