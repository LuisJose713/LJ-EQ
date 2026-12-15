#include <ljeq/console_layout.hpp>
#include <ljeq/dpi_geometry.hpp>
#include <iostream>
#include <stdexcept>
#include <vector>

using namespace ljeq;
namespace {
unsigned checks=0;
void check(bool ok){if(!ok)throw std::runtime_error("console geometry");++checks;}
bool contains(ConsoleRect a,ConsoleRect b){
    return b.w>0&&b.h>0&&b.x>=a.x&&b.y>=a.y&&b.x+b.w<=a.x+a.w&&b.y+b.h<=a.y+a.h;
}
bool overlaps(ConsoleRect a,ConsoleRect b){
    return a.x<b.x+b.w&&b.x<a.x+a.w&&a.y<b.y+b.h&&b.y<a.y+a.h;
}
void group(ConsoleRect bounds,const std::vector<ConsoleRect>& controls){
    for(unsigned i=0;i<controls.size();++i){
        check(contains(bounds,controls[i]));
        for(unsigned j=0;j<i;++j)check(!overlaps(controls[i],controls[j]));
    }
}
void verify(ConsoleLayout c){
    check(c.enabled()==(c.width>=1100&&c.height>=650));
    if(!c.enabled())return;
    const ConsoleRect client{0,0,c.width,c.height};
    const auto n=c.navigation(),p=c.panel(),i=c.inspector(),b=c.bank(),f=c.footer();
    group(client,{n,p,i,f});
    check(p.y==n.y+n.h&&p.x==0&&b.w==p.w&&b.x==p.x&&contains(p,b));
    check(b.y+b.h==p.y+p.h&&b.h>=196&&b.y-p.y>=206);
    check(i.x==0&&i.w==c.width&&i.y==p.y+p.h+studio_panel_gap);
    check(f.y+f.h==c.height&&f.y==i.y+i.h+studio_panel_gap);
    check(c.meters()==(c.show_meters&&c.width>=1200));
    if(c.meters()){
        const auto m=c.meter();group(client,{n,p,i,f,m});
        check(m.x==p.x+p.w+studio_panel_gap&&m.y==p.y&&m.h==p.h&&m.x+m.w==c.width);
    }else check(c.meter().w==0&&p.w==c.width);
    group(f,{c.gain(),c.preamp(),c.status()});
    check(c.gain().w>=214&&c.status().w>=680);
    std::vector<ConsoleRect> nav{c.bypass()};
    for(unsigned k=0;k<8;++k)nav.push_back(c.navigation_item(k));
    for(unsigned k=0;k<4;++k)if(c.history(k).w)nav.push_back(c.history(k));
    group(n,nav);
    check(!c.navigation_item(8).w&&!c.history(2).w&&c.history(3).w);
    std::vector<ConsoleRect> controls{c.filter()};
    for(unsigned k=0;k<3;++k){
        const auto r=c.field(k),d=c.dial(k);
        check(contains(c.parameter(k),r)&&contains(c.parameter(k),d)&&r.w>=90&&d.w>=60);
        controls.push_back(d);controls.push_back(r);controls.push_back({r.x,r.y-23,r.w,18});
    }
    for(unsigned k=0;k<6;++k)controls.push_back(c.command(k));
    group(i,controls);
    check(!c.lane(0,0).w&&!c.lane(16,16).w&&!c.lane(4,4).w&&!c.field(3).w&&!c.command(6).w);
    for(unsigned count=5;count<=16;++count){
        for(unsigned k=0;k<count;++k){
            const auto lane=c.lane(k,count),slider=c.fader(k,count);
            check(contains(b,lane)&&slider.w>=58&&slider.h>=134);
            group(lane,{slider,c.frequency(k,count),c.value(k,count)});
            if(k)check(lane.x==c.lane(k-1,count).x+c.lane(k-1,count).w);
            if(k+1==count)check(lane.x+lane.w==b.x+b.w-12);
        }
    }
}
}
int main(){
    for(int w:{420,899,900,1099,1100,1199,1200,1264,1279,1280,1366,1440,1600,1920,2560,3840,7680})
        for(int h:{240,609,610,649,650,672,700,759,760,820,849,850,1080,2160,4320})
            for(bool meters:{false,true})verify({w,h,meters});
    for(int w=1100;w<1800;++w)verify({w,650,true});
    std::cout<<"PASS: "<<checks<<" console geometry checks\n";
}
