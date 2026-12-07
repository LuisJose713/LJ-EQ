#include <ljeq/studio_layout.hpp>
#include <ljeq/dpi_geometry.hpp>
#include <stdexcept>
#include <iostream>
using namespace ljeq;
void check(bool b){if(!b)throw std::runtime_error("layout regression");}
bool intersects(StudioRect a,StudioRect b){return a.x<b.x+b.w&&b.x<a.x+a.w&&a.y<b.y+b.h&&b.y<a.y+a.h;}
unsigned validate(int w,int h){
    unsigned cases=0;
    for(unsigned count=5;count<=16;++count){
        StudioLayout l{w,h};auto g=l.graph_panel(),p=l.inspector();
        check(g.w>=574&&g.h>=308&&p.w==270&&!intersects(g,p)&&l.graph().valid());
        const auto title=l.graph_title(),route=l.graph_action(false),test=l.graph_action(true),source=l.graph_source();
        check(!intersects(title,route)&&!intersects(route,test)&&title.w>0);
        if(source.w>0)check(!intersects(source,title)&&!intersects(source,route)&&!intersects(source,test));
        for(unsigned i=0;i<6;++i){
            const auto m=l.metric(i);
            check(m.w>=75&&m.x>=g.x&&m.x+m.w<=g.x+g.w&&m.y+m.h<=l.graph().top);
            if(i)check(!intersects(m,l.metric(i-1)));
        }
        const StudioRect toolbar{20,l.band_toolbar_y(),w-40,25};
        check(!intersects(toolbar,g)&&!intersects(toolbar,p));
        check(g.h==h-174&&g.y+g.h<toolbar.y&&toolbar.y+toolbar.h<=h-43);
        ++cases;
    }
    return cases;
}
int main(){
    unsigned cases=0;
    for(int w:{900,1100,1440,1919,1920,2560,3840})for(int h:{610,760,900,1440,2160})cases+=validate(w,h);
    for(int width:{1920,2560,3840})for(unsigned dpi:{96u,120u,144u,168u,192u,240u,288u}){
        const int height=width==1920?1080:width==2560?1440:2160;
        const DpiGeometry d{dpi};
        // Reserve physical space for window chrome; only supported client
        // sizes are tested. Smaller windows require lower OS scaling.
        const auto w=d.extent(width-32),h=d.extent(height-100);
        if(w>=900&&h>=610)cases+=validate(w,h);
        else if(w>=420&&h>=240){
            StudioLayout l{w,h};check(l.compact()&&l.graph().valid());
        }
        if(w>=420&&h>=240){
            const auto g=StudioLayout{w,h}.graph();
            const auto n=response_samples((g.right-g.left)*d.factor());
            check(n>=601&&n<=4096);
            for(double hz:{20.,100.,1000.,10000.,20000.}){
                const auto pixel=d.px(g.x(hz));
                const auto logical=d.dip(pixel);
                check(std::abs(logical-g.x(hz))<=.5/d.factor()+1e-9);
            }
        }
    }
    for(int w:{420,560,899,900,1280})for(int h:{240,360,609,610,900}){
        StudioLayout l{w,h};if(!l.compact())continue;
        const auto p=l.graph_panel(),selector=l.compact_profile();
        check(p.x>=0&&p.y>=40&&p.x+p.w<=w&&p.y+p.h<=h&&l.graph().valid());
        check(selector.x>=0&&selector.x+selector.w<=w&&selector.y+30<p.y);
    }
    std::cout<<"OK: "<<cases<<" layout combinations, 5-16 bands, Full HD/QHD/UHD and DPI scaling\n";
}
