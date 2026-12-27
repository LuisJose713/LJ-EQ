#include <source_location>
#include <string>
#include <ljeq/studio_layout.hpp>
#include <ljeq/menu_layout.hpp>
#include <ljeq/dpi_geometry.hpp>
#include <stdexcept>
#include <iostream>
using namespace ljeq;
void check(bool b,std::source_location loc=std::source_location::current()){if(!b)throw std::runtime_error("layout regression at line "+std::to_string(loc.line()));}
bool intersects(StudioRect a,StudioRect b){return a.x<b.x+b.w&&b.x<a.x+a.w&&a.y<b.y+b.h&&b.y<a.y+a.h;}
unsigned validate(int w,int h){
    unsigned cases=0;
    for(unsigned count=5;count<=16;++count)for(bool graphic:{false,true})for(bool meters:{false,true}){
        StudioLayout l{w,h,meters,graphic};const auto g=l.graph_panel(),p=l.inspector();
        const auto c=l.console();const auto plot=l.graph();
        check(c.enabled()&&g.w>=600&&g.h>=442&&!intersects(g,p)&&plot.valid());
        check(plot.top>=g.y+55&&plot.bottom-plot.top>=130&&plot.bottom+45<c.bank().y);
        check(plot.left>g.x&&plot.right<g.x+g.w&&p.x+p.w==w&&g.x+g.w+1+c.meter_width()==p.x);
        const auto title=l.graph_title();
        check(title.x>=c.view(1).x+c.view(1).w&&title.x+title.w<=c.history(0).x);
        if(meters)for(unsigned i=0;i<6;++i){
            const auto m=l.metric(i);
            const auto t=c.telemetry();
            check(m.w>=(c.meter_column()?70:90)&&m.x>=t.x&&m.x+m.w<=t.x+t.w);
            check(m.y>=c.bank().y+c.bank().h&&m.y+m.h<=c.footer().y+(c.meter_column()?70:0));
            if(i)check(!intersects(m,l.metric(i-1)));
        }
        check(c.lane(count-1,count).x+c.lane(count-1,count).w<=g.x+g.w);
        check(StudioLayout{w,h,false,graphic}.graph().bottom>=plot.bottom);
        check(StudioLayout{w,h,meters,false}.graph().bottom>=plot.bottom);
        ++cases;
    }
    return cases;
}
// The compact window is the center panel of the full console, down to the
// header controls, graph margins, grid and footer. Only the origin changes.
void same_panel(){
    const StudioLayout full{1600,785};
    {
        ljeq_settings_v1 bank{};
        bank.count=5;
        bank.bands[0].hz=60;bank.bands[1].hz=1000;bank.bands[2].hz=8000;
        bank.bands[3].hz=1001;bank.bands[4].hz=200;
        auto marks=full.numbered_handles(bank,1);
        check(marks[0]&&!marks[1]&&marks[2]&&!marks[3]&&marks[4]);
        bank.bands[3].hz=2000;
        marks=full.numbered_handles(bank,1);
        check(marks[1]&&marks[3]);
        StudioLayout mini{480,300};mini.curve_only=true;
        for(bool label:mini.numbered_handles(bank,0))check(!label);
        mini.curve_only=false;mini.graphic=true;
        for(bool label:mini.numbered_handles(bank,0))check(!label);
    }
    auto hidden=full;hidden.sidebar=false;
    check(hidden.graph().left==full.graph().left-full.console().rail());
    check(hidden.graph().right==full.graph().right);
    hidden.band_panel=false;
    check(hidden.graph().right==full.graph().right+full.console().strip());
    check(!hidden.inspector().w&&hidden.graph_panel().w==hidden.width-2);
    for(double hz:{20.,100.,1000.,20000.})check(std::abs(hidden.graph().hz(hidden.graph().x(hz))-hz)<1.e-7);
    const auto panel=full.graph_panel();
    const StudioLayout compact{panel.w,full.console().bank().y-panel.y};
    check(compact.compact()&&compact.width==1050&&compact.height==547);
    auto same=[&](auto big,auto small){
        check(big.x-panel.x==small.x&&big.y-panel.y==small.y&&big.w==small.w&&big.h==small.h);
    };
    same(full.graph_title(),compact.graph_title());
    for(unsigned i=0;i<2;++i){
        same(full.console().view(i),compact.console().view(i));
        same(full.console().history(i),compact.console().history(i));
    }
    const auto a=full.graph(),b=compact.graph();
    check(a.left-panel.x==b.left&&a.top-panel.y==b.top);
    check(a.right-panel.x==b.right&&a.bottom-panel.y==b.bottom);
    same(full.band_readout(90,3.8),compact.band_readout(90,3.8));
}
void check_compact(const StudioLayout& l){
    const auto c=l.console();
    const auto g=l.graph();
    check(!c.enabled()&&!c.meters()&&!c.history(2).w&&!c.history(3).w);
    check(c.view(1).x+c.view(1).w<=c.history(0).x&&c.history(1).x+c.history(1).w<=l.width);
    check(c.view(0).w>0&&c.view(1).w>0&&c.history(0).w>0&&c.history(1).w>0);
    check(c.bank_visible()==l.graphic&&g.valid()!=l.graphic);
    if(l.graphic){
        check(c.bank().y>=c.view(0).y+c.view(0).h&&!l.graph_title().w);
        check(c.bank().y+c.bank().h==l.height);
        return;
    }
    check(!c.bank().h&&c.band_at(l.width/2,l.height/2,16)==16);
    const auto title=l.graph_title();
    check(title.w>=322&&title.x>=0&&title.x+title.w<=l.width);
    for(auto button:{c.view(0),c.view(1),c.history(0),c.history(1)}){
        check(!intersects(title,{button.x,button.y,button.w,button.h}));
        check(button.y+button.h<=g.top-10);
    }
    check(title.y+title.h<=g.top-10);
    check(g.left==46&&g.right==l.width-45&&g.bottom==l.height-47&&g.bottom-g.top>=100);
    check(g.right-g.left-l.summary_width()-6>=(l.short_units()?104:200));
    check(l.summary_width()>=215&&l.summary_width()<=260);
}
int main(){
    wchar_t text[32]{};
    const auto caption=[&](double hz,int width){
        band_frequency_text(text,hz,width);return std::wstring(text);
    };
    check(caption(31.5,36)==L"31.5"&&caption(62.5,90)==L"62.5");
    check(caption(850.25,72)==L"850.25"&&caption(850,72)==L"850");
    check(caption(1000,36)==L"1k"&&caption(16000,70)==L"16k");
    check(caption(1250,56)==L"1.25k"&&caption(12420,76)==L"12.42k");
    same_panel();
    const std::array<double,5> peak{0.,2.,6.,2.,0.},cut{0.,-2.,-6.,-2.,0.};
    for(const auto span:{filter_span(peak,6),filter_span(cut,-6)}){
        check(span.valid()&&span.left==.3125&&span.right==.6875);
    }
    const auto low=filter_span(std::array<double,3>{6,3,0},6);
    const auto high=filter_span(std::array<double,3>{0,-3,-6},-6);
    check(low.left==0&&low.right==.5&&high.left==.5&&high.right==1);
    check(!filter_span(peak,0).valid()&&!filter_span(peak,-6).valid()&&!filter_span({},6).valid());
    check(!filter_span(std::array<double,3>{0,NAN,0},5).valid());
    check(!filter_span(std::array<double,3>{5,0,5},5).valid());
    const std::array<double,4> response{{-3.,4.,2.,-8.}};
    check(plotted_gain(response,20)==-3.&&plotted_gain(response,20000)==-8.);
    check(std::abs(*plotted_gain(response,200)-4.)<1.e-9);
    check(std::abs(*plotted_gain(response,std::sqrt(200.*2000.))-3.)<1.e-9);
    check(!plotted_gain(response,0.)&&!plotted_gain({},1000.)&&!plotted_gain(response,NAN));
    check(!plotted_gain(std::array<double,2>{0.,NAN},630.));
    for(unsigned i=0;i<zone_names.size();++i){
        check(frequency_zone(zone_edges[i])==i);
        check(frequency_zone(zone_edges[i+1]-.01)==i);
    }
    check(frequency_zone(20000)==6);
    for(int width:{420,711,712,899,900,992,1240,1920,3840})
    for(int height:{240,344,345,550,609,610,720,768,1024,1200})
    for(bool graphic:{false,true})for(bool minimal:{false,true})for(bool meters:{false,true}){
        const StudioLayout l{width,height,meters,graphic,0,minimal};
        const auto plot=l.graph();
        const auto caption=l.probe_caption();
        const auto probe=l.probe(response,plot.x(200),plot.y(4));
        if(l.minimal()||!plot.valid())check(!probe&&!caption.w);
        else{
            check(probe&&std::abs(probe->hz-200)<1.e-8&&std::abs(probe->db-4)<1.e-8);
            check(caption.x>=plot.left&&caption.w>=104&&caption.y>plot.bottom+20);
            check(caption.x+caption.w+6<=plot.right-l.summary_width());
            check(caption.y+caption.h<(l.compact()?l.height:l.console().bank().y));
            check(l.probe(response,plot.left,plot.y(-3)).value().db==-3.);
            check(l.probe(response,plot.right,plot.y(-8)).value().db==-8.);
            check(!l.probe(response,plot.left-1,plot.y(-3))&&!l.probe(response,plot.right+1,plot.y(-8)));
            check(!l.probe(response,plot.x(200),plot.y(4)+11)&&!l.probe(response,plot.x(200),plot.top-1));
            check(!l.probe({},plot.left,plot.y(-3))&&!l.probe(response,NAN,plot.top)&&!l.probe(response,plot.left,NAN));
        }
        if(!l.zone_ruler()){check(!l.zone_cell(0).w);continue;}
        check(!l.minimal()&&plot.valid()&&plot.bottom-plot.top>=210);
        int edge=int(plot.left);
        for(unsigned i=0;i<zone_names.size();++i){
            const auto cell=l.zone_cell(i);
            check(cell.x==edge&&cell.w>=36&&cell.h>0&&cell.y+cell.h<plot.top);
            check(cell.y>l.graph_title().y+l.graph_title().h);
            check(cell.y>l.console().view(0).y+l.console().view(0).h);
            edge=cell.x+cell.w;
        }
        check(edge==plot.right&&!l.zone_cell(7).w);
    }
    for(unsigned scale:{96u,120u,144u,168u,192u}){
        const DpiGeometry d{scale};
        for(int w:{420,460,711,899,900,992,1280,1920,3840})for(int h:{240,280,609,610,800,1080}){
            StudioLayout l{w,h,true,false,0,true};
            const auto g=l.graph();
            check(g.valid());
            if(l.compact()){
                check(l.minimal()&&!l.graph_title().w&&!l.console().feedback().w);
                for(double f:{20.,56.4775,630.,20000.})for(double db:{-24.,0.,7.5,24.}){
                    const auto x=d.px(g.x(f)),y=d.px(g.y(db));
                    check(x>=d.px(12)&&x<=d.px(w-12)&&y>=d.px(12)&&y<=d.px(h-12));
                    check(std::abs(g.x(g.hz(d.dip(x)))-g.x(f))<=.51);
                    check(std::abs(g.gain(d.dip(y))-db)<.2);
                }
            }else{
                const auto c=l.console();
                const auto u=c.system_usage(),info=c.feedback(),margin=c.margin_readout();
                check(!l.minimal()&&info.w>=290&&d.px(u.x+u.w)<d.px(info.x));
                check(d.px(info.x+info.w)<d.px(margin.x)&&margin.x+margin.w<=w);
                check(margin.y+margin.h<=h&&margin.y>=c.footer().y+72);
            }
        }
    }
    unsigned cases=0;
    // The menu bar uses a centered 16-DIP vector icon, a stable 6-DIP
    // icon/text gap, balanced outer margins and a touch target taller than
    // the glyph. Verify the contract at every supported scale.
    check(MenuStyle::bar_height==30);
    check(MenuStyle::bar_left==MenuStyle::inset+MenuStyle::icon_size+MenuStyle::icon_gap);
    check(MenuStyle::bar_right==10&&MenuStyle::inset==8&&MenuStyle::icon_gap==6);
    for(unsigned dpi:{96u,120u,144u,168u,192u,240u,288u,384u}){
        const DpiGeometry d{dpi};
        check(d.px(MenuStyle::bar_height)>=d.px(MenuStyle::icon_size)+d.px(10));
        check(d.px(MenuStyle::bar_left)-d.px(MenuStyle::inset)-d.px(MenuStyle::icon_size)==d.px(MenuStyle::icon_gap));
    }
    // Both menu renderers must expose mnemonics under the same conditions.
    for(bool always:{false,true})for(bool alt:{false,true})for(bool no_accel:{false,true}){
        check(hide_mnemonics(true,always,alt,no_accel)==(!always&&!alt));
        check(hide_mnemonics(false,always,alt,no_accel)==no_accel);
    }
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
            else check_compact(l);
        }
    }
    for(int w:{420,425,559,560,711,712,713,899,900,1280})for(int h:{240,360,609,610,900}){
        StudioLayout l{w,h};if(!l.compact())continue;
        const auto p=l.graph_panel();
        check(p.x==0&&p.y==0&&p.w==w&&p.h==h&&l.graph().valid());
        check_compact(l);
    }
    // Reclaim the menu row for the panel without immediately reopening the
    // console. Both axes independently trigger compact mode at every DPI.
    for(unsigned dpi:{96u,120u,144u,168u,192u,240u,288u,384u,480u}){
        const DpiGeometry d{dpi};
        for(bool graphic:{false,true})for(bool meters:{false,true})
        for(int w:{420,899,900,901,1920})for(int h:{240,580,609,610,611,720}){
            const auto width=d.extent(d.px(w)),height=d.extent(d.px(h));
            const auto expanded=d.extent(d.px(h)+d.px(MenuStyle::bar_height));
            const StudioLayout attached{width,height,meters,graphic};
            const StudioLayout hidden{width,expanded,meters,graphic,expanded-height};
            check(attached.compact()==hidden.compact());
            if(!hidden.compact())continue;
            check_compact(hidden);
            if(graphic)continue;
            const auto g=hidden.graph();
            for(unsigned count=5;count<=16;++count)for(unsigned i=0;i<count;++i){
                const double hz=20*std::pow(1000.,double(i)/(count-1));
                check(g.x(hz)>=11&&g.x(hz)<=width-11&&g.y(24)>=11&&g.y(-24)<=expanded-11);
                check(hidden.console().band_at(g.x(hz),g.y(0),count)==count);
            }
        }
    }
    std::cout<<"OK: "<<cases<<" layout combinations, 5-16 bands, Full HD/QHD/UHD and DPI scaling\n";
}
