#include <source_location>
#include <string>
#include <ljeq/console_layout.hpp>
#include <ljeq/design_layout.hpp>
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
void add(std::vector<ConsoleRect>& list,ConsoleRect r){if(r.w)list.push_back(r);}
void verify(ConsoleLayout c){
    check(c.enabled()==(c.width>=900&&c.height>=610));
    if(!c.enabled()){
        const auto p=c.panel();
        check(!c.system_usage().w&&!c.band_heading().w&&!c.sidebar_toggle().w&&!c.inspector_toggle().w);
        check(!c.side().w&&!c.menu_item(0).w&&!c.tool(0).w&&!c.kind(0).w&&!c.channel(0).w&&!c.fall().w);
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
    const auto p=c.panel(),side=c.side(),deck=c.inspector(),bank=c.bank(),fall=c.fall();
    // Header, dock, graph column, band deck, output column and status never collide.
    std::vector<ConsoleRect> regions{c.header(),p,side,c.footer()};
    add(regions,c.navigation());add(regions,deck);group(client,regions);
    check(p.y==c.content_top()&&p.x==c.content_left()&&p.x+p.w==c.content_right()&&side.x>p.x+p.w);
    check(side.x+side.w==c.width-studio_margin&&c.content_bottom()==c.height-studio_status_height);
    check(p.w>=600&&side.w>=150&&side.w<=180);
    // Header controls stay whole on one or two rows.
    std::vector<ConsoleRect> head{c.logo(),c.bypass(),c.test(),c.save(),c.profile()};
    for(unsigned i=0;i<ConsoleLayout::menu_count;++i)head.push_back(c.menu_item(i));
    for(unsigned i=0;i<4;++i)head.push_back(c.history(i));
    group(c.header(),head);check(c.profile().w>=150&&!c.menu_item(ConsoleLayout::menu_count).w);
    check(c.two_rows()==(c.content_top()==92));
    // The dock only contains navigation controls.
    if(c.sidebar){
        std::vector<ConsoleRect> nav;
        for(unsigned k=0;k<ConsoleLayout::navigation_count;++k)nav.push_back(c.navigation_item(k));
        group(c.dock_pill(),nav);
        group(c.navigation(),{c.dock_pill()});
    }else check(!c.rail()&&!c.navigation().w&&!c.navigation_item(0).w);
    check(!c.navigation_item(ConsoleLayout::navigation_count).w);
    // Output column: readouts above the preamp, never over the meters.
    std::vector<ConsoleRect> output{c.gain_title(),c.headroom_button(),c.preamp(),c.gain(),c.margin_readout(),c.output(),c.route()};
    if(c.meters()){add(output,c.meter());add(output,c.telemetry());check(c.meter().h>=180&&c.meter().w>=120);}
    else check(!c.meter().w&&!c.telemetry().w);
    group(side,output);
    check(c.readout_rows()==2||c.readout_rows()==4||c.readout_rows()==6);
    check(c.gain().w>=130&&c.preamp().w>=120);
    group(c.footer(),{c.system_usage(),c.feedback()});
    // Toolbar above the graph.
    std::vector<ConsoleRect> toolbar{c.view(0),c.view(1),c.advice(),c.count(),c.inspector_toggle()};
    for(unsigned i=0;i<4;++i)add(toolbar,c.tool(i));
    group(p,toolbar);
    // The dock button stays in place whether or not the dock is shown.
    const auto toggle=c.sidebar_toggle();
    check(toggle.x==studio_margin+11&&toggle.y==c.content_top()+6&&toggle.x+toggle.w<=c.view(0).x-8);
    if(c.sidebar)check(toggle.y+toggle.h<=c.navigation().y);
    check(!c.view(2).w&&!c.tool(4).w&&c.tool(0).w>0&&c.tool(1).w>0);
    // Graph, waterfall and band bank stack inside the panel.
    check(contains(p,bank)&&bank.y+bank.h==p.y+p.h&&bank.w==p.w);
    if(fall.w){
        check(c.waterfall&&!c.graphic&&contains(p,fall)&&!overlaps(fall,bank));
        check(fall.y-(c.view(0).y+c.view(0).h)>=200);
    }
    check((fall.w?fall.y:bank.y)-(c.view(0).y+c.view(0).h)>=(c.graphic?100:180));
    // Band deck.
    check(c.inspector_visible()==c.band_panel&&(deck.w>0)==c.band_panel);
    if(deck.w){
        check(deck.h>=154&&deck.y+deck.h==c.content_bottom()&&c.bank_floor()<deck.y);
        std::vector<ConsoleRect> controls{c.band_step(0),c.band_step(1),c.command(0),c.command(1),c.command(2),c.command(3),c.command(4)};
        for(unsigned i=0;i<3;++i)controls.push_back(c.kind(i));
        for(unsigned i=0;i<5;++i)controls.push_back(c.channel(i));
        for(unsigned i=0;i<3;++i){
            const auto cell=c.parameter(i),dial=c.dial(i),field=c.field(i);
            check(contains(deck,cell)&&contains(cell,dial)&&contains(cell,field)&&!overlaps(dial,field));
            check(dial.w>=62&&dial.h>=58&&field.w>=80);
            controls.push_back(dial);controls.push_back(field);controls.push_back({cell.x,cell.y+4,cell.w,14});
        }
        group(deck,controls);
    }else check(!c.band_heading().w&&!c.filter().w&&!c.command(0).w&&!c.dial(1).w&&!c.field(2).w&&!c.kind(0).w&&!c.channel(0).w);
    check(!c.lane(0,0).w&&!c.lane(16,16).w&&!c.lane(4,4).w&&!c.field(3).w&&!c.dial(3).w&&!c.command(5).w&&!c.kind(3).w&&!c.channel(5).w);
    for(unsigned count=5;count<=LJEQ_MAX_BANDS;++count){
        std::vector<ConsoleRect> lanes;
        for(unsigned k=0;k<count;++k){
            const auto lane=c.lane(k,count),slider=c.fader(k,count);
            lanes.push_back(lane);
            check(lane.w>=25&&c.band_at(lane.x+lane.w/2,lane.y+lane.h/2,count)==k);
            check(c.band_at(lane.x,c.footer().y,count)==count);
            if(c.graphic){
                check(slider.h>=28);
                group(lane,{slider,c.frequency(k,count),c.value(k,count)});
            }else{
                check(!slider.w&&!c.value(k,count).w&&contains(lane,c.frequency(k,count)));
            }
        }
        group(bank,lanes);
    }
}
} // namespace
void check_fader_bank(){
    for(double w:{420.,460.,640.,785.,899.,1440.})for(double h:{240.,310.,550.,900.})
        for(unsigned count:{12u,16u,18u,24u,28u,31u}){
            design::Layout l;
            l.W=w;l.H=h;l.compact=w<900||h<610;l.graphic=true;
            const auto area=l.fader_area(count);
            std::vector<design::Rect> controls;
            for(unsigned i=0;i<count;++i){
                const auto f=l.fader(i,count),chip=l.chip(i,count);
                check(f.w>=20&&f.h>=44&&chip.w>=20&&chip.h>=24);
                check(area.contains(f.cx(),f.cy())&&l.chip_at(chip.cx(),chip.cy(),count)==i);
                for(const auto& r:{f,chip}){
                    check(r.x>=0&&r.right()<=w&&r.y>=48&&r.bottom()<=h);
                    for(const auto& earlier:controls)check(!r.intersects(earlier));
                    controls.push_back(r);
                }
            }
        }
}
void check_navigation(){
    for(const bool advisor:{false,true})for(const bool sidebar:{false,true}){
        design::Layout l;
        l.advisor=advisor;l.sidebar=sidebar;
        check(l.dock().empty()==!sidebar&&l.observations().empty()==!advisor);
        const unsigned count=advisor?5:4;
        for(unsigned i=0;i<count;++i){
            const auto r=l.nav(i);
            check(r.empty()==!sidebar);
            if(sidebar)check(l.dock().contains(r.cx(),r.cy())&&(!i||r.y==l.nav(i-1).bottom()+4));
        }
        check(l.nav(count).empty());
        if(sidebar)check(l.dock().bottom()==l.nav(count-1).bottom()+7);
        l.compact=true;
        l.W=420;l.H=240;
        check(l.graph().y-15>l.redo().bottom()&&l.graph().bottom()<=l.H-12);
        const auto status=l.compact_status();
        check(status.w>=190&&status.x>l.view_group().right()&&status.right()<l.undo().x);
        check(l.dock().empty()&&l.nav(0).empty());
        check(2*design::marker_radius(l.graph().w,31)<l.graph().w/31);
        check(design::marker_radius(1164,31)==11.);
    }
}
int main(){
    check_navigation();
    check_fader_bank();
    for(int w:{900,901,991,1099,1100,1200,1263,1264,1280,1366,1440,1600,1920,2560,3840,7680})
        for(int h:{610,611,649,679,680,699,700,739,740,759,760,779,780,839,840,900,1080,1440,2160,4320})
            for(bool graphic:{false,true})for(bool sidebar:{false,true})for(bool band:{false,true})for(bool fall:{false,true})
                verify({w,h,true,graphic,0,sidebar,band,fall});
    for(int w=900;w<=1700;++w)for(bool graphic:{false,true})verify({w,610,true,graphic});
    for(int h=610;h<=1200;++h){verify({900,h,true,false,0,true,true,true});verify({1440,h,true,true});}
    // Hiding the dock or the deck gives the space back to the graph.
    for(int w=900;w<=2560;w+=20)for(int h:{610,720,900,1080}){
        const ConsoleLayout open{w,h};
        auto hidden=open;hidden.sidebar=false;
        check(hidden.panel().w==open.panel().w+open.rail()-4&&hidden.side().x==open.side().x);
        auto wide=open;wide.band_panel=false;
        check(!wide.inspector_visible()&&wide.panel().h>open.panel().h&&wide.panel().w==open.panel().w);
        check(wide.inspector_toggle().x==open.inspector_toggle().x);
    }
    check(system_cpu_percent({0,0,0},{50,80,20})==50);
    check(system_cpu_percent({0,0,0},{100,100,0})==0);
    check(system_cpu_percent({0,0,0},{0,50,50})==100);
    check(system_cpu_percent({1,2,3},{1,2,3})==-1);
    check(system_cpu_percent({1,2,3},{0,3,4})==-1);
    check(system_cpu_percent({0,0,0},{10,9,20})==-1);
    for(int w:{420,480,711,899,900})for(int h:{240,280,341,342,609})
        for(bool meters:{false,true})for(bool graphic:{false,true})verify({w,h,meters,graphic});
    for(int w=420;w<=900;++w)for(int h:{240,280,341,342,609})verify({w,h,false,true});
    std::cout<<"PASS: "<<checks<<" console geometry checks\n";
}
