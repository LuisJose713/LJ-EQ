#include <ljeq/console_layout.hpp>
#include <iostream>
#include <stdexcept>
using namespace ljeq;
bool contains(ConsoleRect a,ConsoleRect b){return b.w>0&&b.h>0&&b.x>=a.x&&b.y>=a.y&&b.x+b.w<=a.x+a.w&&b.y+b.h<=a.y+a.h;}
bool overlaps(ConsoleRect a,ConsoleRect b){return a.x<b.x+b.w&&b.x<a.x+a.w&&a.y<b.y+b.h&&b.y<a.y+a.h;}
int main(){static_assert(studio_margin==0&&studio_panel_gap==2&&studio_workspace_top==56&&studio_footer_height==48);unsigned checks=0;auto check=[&](bool ok){if(!ok)throw std::runtime_error("console geometry");++checks;};
for(int w:{420,899,900,1199,1200,1280,1440,1920,2560,3840,7680})for(int h:{240,609,610,759,760,820,1080,2160,4320}){
ConsoleLayout l{w,h};check(l.enabled()==(w>=1200&&h>=760));if(!l.enabled())continue;
const ConsoleRect client{0,0,w,h};auto n=l.navigation(),p=l.panel(),i=l.inspector(),b=l.bank(),g=l.gain();
for(auto r:{n,p,i,g}){check(contains(client,r));}check(!overlaps(n,p)&&!overlaps(p,i)&&!overlaps(p,g)&&!overlaps(i,g));check(contains(p,b));check(b.h>=160&&b.h<=240);check(l.meters()==(w>=1440));if(l.meters()){auto m=l.meter();check(contains(client,m)&&!overlaps(p,m)&&!overlaps(i,m)&&!overlaps(n,m)&&!overlaps(g,m));}else check(l.meter().w==0);check(b.y>p.y+97+120);
const auto footer=l.footer(),status=l.status();check(contains(client,footer));check(footer.h==48&&g.y==footer.y+17&&status.y==g.y&&g.h==26&&status.h==26);
check(n.x==studio_margin&&footer.x==studio_margin&&footer.x+footer.w==w-studio_margin&&footer.y+footer.h==h-studio_margin);
check(n.y==studio_workspace_top&&n.w==w&&n.h==34&&p.y==n.y+n.h&&i.y==p.y&&i.h==p.h);
check(p.x==studio_margin&&i.x-(p.x+p.w)==studio_panel_gap&&footer.y-(p.y+p.h)==studio_panel_gap);
if(l.meters()){const auto m=l.meter();check(m.x-(i.x+i.w)==studio_panel_gap&&m.x+m.w==w-studio_margin&&m.y==p.y&&m.h==p.h);}else check(i.x+i.w==w-studio_margin);check(contains(footer,g)&&contains(footer,status));check(!overlaps(g,status));check(!overlaps(footer,n)&&!overlaps(footer,p)&&!overlaps(footer,i));if(l.meters())check(!overlaps(footer,l.meter()));
for(int editorY:{i.y+64,i.y+154}){const ConsoleRect solo{i.x+14,editorY+250,115,30},domain{i.x+139,editorY+250,115,30},channel{i.x+14,editorY+286,240,30};check(contains(i,solo)&&contains(i,domain)&&contains(i,channel));check(!overlaps(solo,domain)&&!overlaps(solo,channel)&&!overlaps(domain,channel));}
for(unsigned nav=0;nav<8;++nav){const auto item=l.navigation_item(nav);check(contains(n,item)&&item.y>=n.y+2);if(nav){const auto prior=l.navigation_item(nav-1);check(!overlaps(item,prior));check(item.x-prior.x-prior.w==((nav==4||nav==6)?16:4));}}
check(l.navigation_item(8).w==0);
for(unsigned count=5;count<=16;++count)for(unsigned k=0;k<count;++k){auto f=l.fader(k,count),v=l.value(k,count);check(contains(b,f)&&contains(b,v));check(f.h>=118&&v.h==35);check(!overlaps(f,v));if(k)check(!overlaps(f,l.fader(k-1,count)));}
check(l.fader(0,0).w==0&&l.fader(16,16).w==0);
}std::cout<<"PASS: "<<checks<<" console geometry checks\n";}
