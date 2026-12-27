#include <source_location>
#include <string>
#include <ljeq/console_layout.hpp>
#include <ljeq/dpi_geometry.hpp>
#include <ljeq/system_usage.hpp>
#include <iostream>
#include <stdexcept>
#include <vector>

using namespace ljeq;
namespace {
unsigned checks=0;
void check(bool ok,std::source_location loc=std::source_location::current()){if(!ok)throw std::runtime_error("console geometry at line "+std::to_string(loc.line()));++checks;}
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
    check(c.enabled()==(c.width>=900&&c.height>=610));
    if(!c.enabled()){
        const auto p=c.panel();
        check(!c.system_usage().w&&!c.band_heading().w&&!c.sidebar_toggle().w&&!c.inspector_toggle().w);
        check(p.x==0&&p.y==0&&p.w==c.width&&p.h==c.height);
        std::vector<ConsoleRect> controls{c.view(0),c.view(1),c.history(0),c.history(1)};
        if(!c.graphic){group(p,controls);check(!c.lane(0,16).w);return;}
        controls.push_back(c.bank());group(p,controls);
        for(unsigned count=5;count<=LJEQ_MAX_BANDS;++count){
            std::vector<ConsoleRect> lanes;
            for(unsigned i=0;i<count;++i){
                const auto lane=c.lane(i,count),slider=c.fader(i,count);
                check(lane.w>=(count<=16?40:25)&&slider.h>=48);
                group(lane,{slider,c.frequency(i,count),c.value(i,count)});
                check(c.band_at(lane.x+lane.w/2,lane.y+lane.h/2,count)==i);
                lanes.push_back(lane);
            }
            group(c.bank(),lanes);
        }
        return;
    }
    const ConsoleRect client{0,0,c.width,c.height};
    const auto n=c.navigation(),p=c.panel(),i=c.inspector(),b=c.bank(),f=c.footer();
    group(client,{n,c.header(),p,i,f});
    check(p.y==c.content_top()&&p.x==c.rail()+1&&b.w==p.w&&contains(p,b));
    check(b.y+b.h+c.metric_height()==p.y+p.h&&b.y-p.y>=240);
    check(f.y+f.h==c.height&&f.x==c.rail()&&f.w+f.x==c.width);
    check(c.meters()==c.show_meters);
    std::vector<ConsoleRect> foot{c.route(),c.test(),c.output(),c.gain(),c.gain_title(),c.preamp(),c.feedback(),c.margin_readout()};
    check(c.output().w>=250&&c.output().x==c.route().x&&c.test().x+c.test().w==c.output().x+c.output().w);
    check(c.route().w>=117&&c.test().w>=120);
    check(c.meter_column()==(c.show_meters&&c.width>=1200));
    if(c.meter_column()){
        const auto meter=c.meter();
        group(client,{n,c.header(),p,i,meter,f});
        check(meter.x==p.x+p.w+1&&meter.x+meter.w==i.x&&i.x+i.w==c.width&&meter.w>=80);
        check(meter.y==p.y&&meter.h==p.h);
        check(c.metric_height()==0&&c.telemetry().w>=6*70);
        foot.push_back(c.telemetry());
    }else if(c.meters()){
        foot.push_back(c.meter());check(c.meter().w>=240&&contains(p,c.telemetry()));
    }else check(!c.telemetry().w&&!c.meter().w);
    const auto usage=c.system_usage();
    check(usage.w==310&&usage.y==c.height-25);
    foot.push_back(usage);
    group(f,foot);
    check(c.gain().w>=130&&c.status().w>=570);
    std::vector<ConsoleRect> nav;
    for(unsigned k=0;k<ConsoleLayout::navigation_count;++k)nav.push_back(c.navigation_item(k));
    group(n,nav);
    check(c.navigation_item(8).y<c.navigation_item(2).y);
    check(c.navigation_item(9).y<c.navigation_item(4).y);
    if(c.expanded_rail()){
        for(auto first:{0u,9u,5u}){
            const auto r=c.navigation_item(first);
            check(r.w>=ConsoleLayout::inline_tools&&r.y>=c.content_top()+24);
            const ConsoleRect heading{r.x,r.y-23,r.w,22};
            for(const auto button:nav)check(!overlaps(heading,button));
        }
    }
    std::vector<ConsoleRect> head{c.profile(),c.save(),c.count(),c.stereo(),c.bypass(),c.inspector_toggle()};
    if(c.history(3).w)head.push_back(c.history(3));
    group(c.header(),head);check(c.profile().w>=155);
    check(c.profile().x+c.profile().w<c.save().x);
    check(c.save().x+c.save().w<c.count().x&&c.count().x+c.count().w<c.stereo().x);
    if(const auto copy=c.history(3);copy.w)
        check(c.save().x+c.save().w<copy.x&&copy.x+copy.w<c.count().x);
    const auto heading=c.band_heading();
    check(heading.h>=48&&heading.y+heading.h==c.filter().y);
    check(heading.x==i.x&&heading.w==i.w);
    group(p,{c.view(0),c.view(1),c.history(0),c.history(1),b});
    check(!c.navigation_item(ConsoleLayout::navigation_count).w&&!c.view(2).w&&!c.history(2).w);
    std::vector<ConsoleRect> controls{heading,c.filter()};
    for(unsigned k=0;k<3;++k){
        const auto r=c.field(k),d=c.dial(k);
        check(contains(c.parameter(k),r)&&contains(c.parameter(k),d)&&r.w>=96&&d.w>=62);
        controls.push_back(d);controls.push_back(r);controls.push_back({r.x,r.y-23,r.w,18});
    }
    for(unsigned k=0;k<6;++k)controls.push_back(c.command(k));
    if(c.band_detail().w)controls.push_back(c.band_detail());
    check(c.dial(0).x+c.dial(0).w<c.field(0).x);
    for(unsigned k=0;k<3;++k)if(c.parameter_range(k).w)controls.push_back(c.parameter_range(k));
    group(i,controls);
    check(!c.lane(0,0).w&&!c.lane(16,16).w&&!c.lane(4,4).w&&!c.field(3).w&&!c.command(6).w);
    for(unsigned count=5;count<=LJEQ_MAX_BANDS;++count){
        for(unsigned k=0;k<count;++k){
            const auto lane=c.lane(k,count),slider=c.fader(k,count);
            check(contains(b,lane)&&lane.w>=36);
            check(c.band_at(lane.x+lane.w/2,lane.y+lane.h/2,count)==k);
            check(c.band_at(lane.x,f.y,count)==count);
            if(c.graphic){
                check(slider.h>=(count<=16?80:28));
                group(lane,{slider,c.frequency(k,count),c.value(k,count)});
            }else{
                check(!slider.w);
                if(lane.h<60)check(contains(lane,c.frequency(k,count))&&!c.value(k,count).w);
                else group(lane,{c.frequency(k,count),c.value(k,count)});
            }
            if(k){
                const auto prev=c.lane(k-1,count);
                if(lane.y==prev.y)check(lane.x==prev.x+prev.w);
                else check(lane.y>=prev.y+prev.h&&lane.x==c.lane(0,count).x);
            }
        }
    }
}
} // namespace
int main(){
    // Keep every action within reach of the last dial. Inspect every
    // height around row, caption and spacing changes through 8K.
    for(int w:{900,991,992,1099,1100,1135,1136,1200,1366,1440,1600,1920,2560,3840,7680})
        for(int h=610;h<=4320;++h){
            const ConsoleLayout c{w,h};
            const auto last=c.parameter(2);
            const auto end=c.navigation_item(7);
            check(contains(c.navigation(),end)&&end.h>=(c.expanded_rail()?42:45));
            for(unsigned k=0;k<3;++k){
                const auto scale=c.parameter_range(k);
                if(scale.w)check(contains(c.parameter(k),scale)&&!overlaps(scale,c.field(k)));
            }
            const auto detail=c.band_detail();
            if(detail.w)check(contains(c.inspector(),detail)&&detail.y>=c.filter().y+c.filter().h&&
                detail.y>=last.y+last.h+6&&detail.y+detail.h<c.actions_top());
            for(unsigned i=0;i<3;++i){
                check(c.dial(i).w==c.dial(i).h&&c.dial(i).w>=62);
                check(c.dial(i).x+c.dial(i).w<c.field(i).x&&c.field(i).w>=96);
            }
            const int gap=c.command(0).y-(detail.w?detail.y+detail.h:last.y+last.h);
            check(gap>=6&&gap<=64);
            for(unsigned k=0;k<6;++k){
                const auto action=c.command(k);
                check(contains(c.inspector(),action));
                if(k>=2)check(action.y>=c.command(k-2).y+c.command(k-2).h+6);
            }
        }
    for(int w=900;w<2500;++w){
        const ConsoleLayout c{w,610},next{w+1,610};
        check(next.rail()>=c.rail()&&next.rail()-c.rail()<=1);
        check(c.rail()<=166&&c.rail()>=78&&c.navigation_item(0).w==c.rail()-12);
        check(c.navigation_item(0).w>=66&&c.gain().w>=130&&c.meter().w>=(c.meter_column()?80:240));
        check(c.feedback().w>=290);
        if(w>=1200)check(c.meter_column()&&c.panel().w>=730);
        check(c.panel().w>=600&&c.profile().w>=155);
    }
    // The tool strip and the independent inspector both give their
    // entire width back to the editor, without displacing the switch.
    for(int w=900;w<=2560;++w)for(int h:{610,720,1080})for(bool graphic:{false,true}){
        const ConsoleLayout open{w,h,true,graphic};
        auto hidden=open;hidden.sidebar=false;
        const auto toggle=hidden.sidebar_toggle();
        check(contains(open.navigation(),open.sidebar_toggle())&&contains(hidden.header(),toggle));
        check(toggle.x==open.sidebar_toggle().x&&toggle.y==open.sidebar_toggle().y);
        check(!hidden.rail()&&!hidden.navigation().w);
        check(hidden.panel().w==open.panel().w+open.rail()&&hidden.inspector().x==open.inspector().x);
        check(hidden.footer().x==0&&hidden.footer().w==w);
        check(hidden.header_origin()>=toggle.x+toggle.w&&hidden.profile().x>=hidden.header_origin()+16);
        for(unsigned k=0;k<ConsoleLayout::navigation_count;++k)check(!hidden.navigation_item(k).w);
        for(bool sidebar:{false,true}){
            auto wide=open;wide.sidebar=sidebar;wide.band_panel=false;
            check(!wide.inspector_visible()&&!wide.inspector().w&&!wide.strip());
            check(!wide.band_heading().w&&!wide.filter().w&&!wide.command(0).w&&!wide.dial(1).w&&!wide.field(2).w);
            check(!wide.band_detail().w&&!wide.meter_column()&&wide.meter().w>=240);
            check(wide.panel().w==open.panel().w+open.strip()+(sidebar?0:open.rail()));
            check(wide.inspector_toggle().x==open.inspector_toggle().x);
            check(contains(wide.header(),wide.inspector_toggle())&&!overlaps(wide.bypass(),wide.inspector_toggle()));
            for(unsigned count:{12u,16u,18u,24u,28u,31u}){
                const auto last=wide.lane(count-1,count);
                check(wide.band_at(last.x+last.w/2,last.y+last.h/2,count)==count-1);
            }
        }
        for(unsigned count:{12u,31u})for(unsigned i=0;i<count;++i){
            const auto lane=hidden.lane(i,count);
            check(contains(hidden.bank(),lane)&&hidden.band_at(lane.x+lane.w/2,lane.y+lane.h/2,count)==i);
        }
    }
    check(system_cpu_percent({0,0,0},{50,80,20})==50);
    check(system_cpu_percent({0,0,0},{100,100,0})==0);
    check(system_cpu_percent({0,0,0},{0,50,50})==100);
    check(system_cpu_percent({1,2,3},{1,2,3})==-1);
    check(system_cpu_percent({1,2,3},{0,3,4})==-1);
    check(system_cpu_percent({0,0,0},{10,9,20})==-1);
    for(int w:{420,899,900,991,992,1099,1100,1199,1200,1264,1279,1280,1359,1360,1366,1440,1600,1920,2560,3840,7680})
        for(int h:{240,609,610,649,650,672,697,698,700,759,760,820,849,850,1080,2160,4320})
            for(bool meters:{false,true})for(bool graphic:{false,true})verify({w,h,meters,graphic});
    for(int w=420;w<=900;++w)for(int h:{240,280,341,342,609})verify({w,h,false,true});
    for(int w=900;w<1800;++w)for(bool graphic:{false,true})verify({w,610,true,graphic});
    std::cout<<"PASS: "<<checks<<" console geometry checks\n";
}
