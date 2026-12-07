#include <ljeq/console_layout.hpp>
#include <iostream>
#include <stdexcept>
using namespace ljeq;
bool contains(ConsoleRect a,ConsoleRect b){return b.w>0&&b.h>0&&b.x>=a.x&&b.y>=a.y&&b.x+b.w<=a.x+a.w&&b.y+b.h<=a.y+a.h;}
bool overlaps(ConsoleRect a,ConsoleRect b){return a.x<b.x+b.w&&b.x<a.x+a.w&&a.y<b.y+b.h&&b.y<a.y+a.h;}
int main(){unsigned checks=0;auto check=[&](bool ok){if(!ok)throw std::runtime_error("console geometry");++checks;};
for(int w:{420,899,900,1199,1200,1280,1440,1920,2560,3840,7680})for(int h:{240,609,610,759,760,820,1080,2160,4320}){
ConsoleLayout l{w,h};check(l.enabled()==(w>=1200&&h>=760));if(!l.enabled())continue;
const ConsoleRect client{0,0,w,h};auto n=l.navigation(),p=l.panel(),i=l.inspector(),b=l.bank(),g=l.gain();
for(auto r:{n,p,i,g}){check(contains(client,r));}check(!overlaps(n,p)&&!overlaps(p,i)&&!overlaps(p,g)&&!overlaps(i,g));check(contains(p,b));check(l.meters()==(w>=1440));if(l.meters()){auto m=l.meter();check(contains(client,m)&&!overlaps(p,m)&&!overlaps(i,m)&&!overlaps(n,m)&&!overlaps(g,m));}else check(l.meter().w==0);check(b.y>p.y+97+120);check(g.y+g.h<=h-78);
for(unsigned count=5;count<=16;++count)for(unsigned k=0;k<count;++k){auto f=l.fader(k,count),v=l.value(k,count);check(contains(b,f)&&contains(b,v));check(!overlaps(f,v));if(k)check(!overlaps(f,l.fader(k-1,count)));}
check(l.fader(0,0).w==0&&l.fader(16,16).w==0);
}std::cout<<"PASS: "<<checks<<" console geometry checks\n";}
