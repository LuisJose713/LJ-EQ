#include <ljeq/studio_layout.hpp>
#include <ljeq/menu_layout.hpp>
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
        check(g.w>=574&&g.h>=308&&(l.console().enabled()?p.w==w:p.w==270)&&!intersects(g,p)&&l.graph().valid());
        const auto title=l.graph_title(),route=l.graph_action(false),test=l.graph_action(true),source=l.graph_source();
        check(!intersects(title,route)&&!intersects(route,test)&&title.w>0);
        check(route.y==test.y&&route.h==test.h&&route.y+route.h+5<=l.graph_header_rule());
        check(title.y+title.h+5<=l.graph_header_rule());
        if(source.w>0)check(!intersects(source,title)&&!intersects(source,route)&&!intersects(source,test));
        for(unsigned i=0;i<6;++i){
            const auto m=l.metric(i);
            check(m.w>=75&&m.x>=g.x&&m.x+m.w<=g.x+g.w&&m.y+m.h<=l.graph().top);
            check(!intersects(m,route)&&!intersects(m,test)&&!intersects(m,title));
            if(l.console().enabled())check(m.y+m.h<=l.graph_header_rule());
            else check(m.y>=l.graph_header_rule()+6);
            if(i)check(!intersects(m,l.metric(i-1)));
        }
        const StudioRect toolbar{20,l.band_toolbar_y(),w-40,25};
        check(p.x+p.w<=w-studio_margin);
        // The old filter toolbar is hidden in console mode.
        if(l.console().enabled()){
            check(g.y==l.console().content_top()&&g.h==l.console().panel_height()&&g.x==studio_margin);
            check(g.y+g.h<p.y&&p.y+p.h<l.console().footer().y);
            check(l.graph().bottom-l.graph().top>=100);
            check(source.x+source.w<=w-640&&source.y+source.h<=studio_workspace_top);
            const auto expanded=StudioLayout{w,h,false}.graph();
            check(expanded.right>=l.graph().right&&expanded.top==l.graph().top);
        }else{
            check(p.y==g.y&&p.h==g.h&&!intersects(toolbar,g)&&!intersects(toolbar,p));
            check(g.y==studio_workspace_top&&g.y+g.h<toolbar.y&&toolbar.y+toolbar.h<=h-43);
            check(g.x==studio_margin&&p.x+p.w==w-studio_margin&&p.x-(g.x+g.w)==studio_panel_gap&&g.y+g.h==h-92);
        }
        if(l.console().enabled())check(l.graph().bottom+40<=l.console().bank().y);
        ++cases;
    }
    return cases;
}
int main(){
    unsigned cases=0;
    // Exercise fractional text widths, DPI rounding and extra OS padding.
    for(unsigned dpi:{96u,120u,144u,168u,192u,240u,288u,384u}){
        const DpiGeometry d{dpi};
        for(float label:{31.5f,48.f,85.25f,98.75f})for(int extra:{0,4,12}){
            const auto measured=d.px(MenuStyle::width(true,label));
            const auto actual=measured+extra;
            const auto shift=MenuStyle::offset(actual,measured);
            const auto icon=shift+d.px(MenuStyle::inset);
            const auto text=shift+d.px(MenuStyle::bar_left);
            check(text>=icon+d.px(MenuStyle::icon_size)+d.px(5));
            check(actual-text-d.px(label)>=d.px(MenuStyle::inset));
            check(d.px(MenuStyle::height(true))>=d.px(MenuStyle::icon_size)+d.px(10));
            check(MenuStyle::width(false,label,40)==MenuStyle::width(false,label)+40+MenuStyle::shortcut_gap);
        }
    }
    for(const auto l:{StudioLayout{420,240},StudioLayout{900,610},StudioLayout{1100,650},StudioLayout{1920,1080},StudioLayout{3840,2160}}){
        const auto g=l.graph();
        for(double hz:{20.,25.,630.,16000.,20000.})for(double db:{-24.,-6.,0.,14.,24.}){
            const auto r=l.band_readout(hz,db);
            check(r.w>0&&r.h>0&&r.x>=g.left&&r.y>=g.top&&r.x+r.w<=g.right&&r.y+r.h<=g.bottom);
            check(r.y+r.h<=g.y(db)-16||r.y>=g.y(db)+16);
        }
    }
    check(StudioLayout{100,80}.band_readout(630,0).w==0);
    for(int w:{900,1099,1100,1199,1200,1440,1919,1920,2560,3840})for(int h:{610,649,650,760,900,1440,2160})cases+=validate(w,h);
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
    // Realistic desktop sizes include non-16:9, portrait and ultrawide
    // displays; compact layout is chosen in logical units, not by mode name.
    struct Screen{int w,h;};
    for(const auto screen:{Screen{1280,720},Screen{1366,768},Screen{1600,900},Screen{1920,1080},Screen{1920,1200},Screen{2048,1080},Screen{2560,1440},Screen{3440,1440},Screen{3840,2160},Screen{5120,1440},Screen{5120,2880},Screen{6016,3384},Screen{7680,4320},Screen{1080,1920},Screen{2160,3840}}){
        for(unsigned dpi:{96u,120u,144u,192u,240u,288u,384u,480u}){
            const DpiGeometry d{dpi};const auto w=d.extent(screen.w-32),h=d.extent(screen.h-100);
            if(w<420||h<240)continue;
            StudioLayout l{w,h};const auto graph=l.graph();check(graph.valid());
            check(graph.left>=0&&graph.top>=0&&graph.right<=w&&graph.bottom<=h);
            if(!l.compact())cases+=validate(w,h);
            else {const auto selector=l.compact_profile();check(selector.x+selector.w<=w&&selector.y+30<graph.top);}
        }
    }
    for(int w:{420,560,899,900,1280})for(int h:{240,360,609,610,900}){
        StudioLayout l{w,h};if(!l.compact())continue;
        const auto p=l.graph_panel(),selector=l.compact_profile();
        check(p.x==0&&p.y>=40&&p.x+p.w==w&&p.y+p.h==h&&l.graph().valid());
        check(selector.x>=0&&selector.x+selector.w<=w&&selector.y+30<p.y);
    }
    std::cout<<"OK: "<<cases<<" layout combinations, 5-16 bands, Full HD/QHD/UHD and DPI scaling\n";
}
