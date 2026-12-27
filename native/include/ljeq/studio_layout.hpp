#pragma once
#include <algorithm>
#include <array>
#include <optional>
#include <span>
#include <cwchar>
#include <ljeq/console_layout.hpp>
#include <ljeq/graph_geometry.hpp>
namespace ljeq {
// Share the same boundaries between the logarithmic ruler and the inspector.
inline constexpr std::array<double,8> zone_edges{20,60,200,500,2200,6000,10000,20000};
inline constexpr std::array<const wchar_t*,7> zone_names{
    L"Subgraves",L"Graves",L"Cuerpo",L"Medios",L"Presencia",L"Brillo",L"Aire"};
inline constexpr unsigned frequency_zone(double hz) noexcept {
    for(unsigned i=1;i<zone_names.size();++i)if(hz<zone_edges[i])return i-1;
    return unsigned(zone_names.size()-1);
}
// Format the frequency button within its actual lane. Preserve fractional
// bass centres such as 31.5 and 62.5 Hz, trimming only redundant decimals.
inline void band_frequency_text(wchar_t (&out)[32],double hz,int width) noexcept {
    const bool kilo=hz>=999.5;
    const double value=kilo?hz/1000.:hz;
    const int places=kilo?(width<50?1:width<64?2:3):
        (width>=64?2:width>=44||hz<100.?1:0);
    const int n=std::swprintf(out,32,L"%.*f",places,value);
    if(n<=0){out[0]=0;return;}
    int end=n;
    if(places){
        while(end>n-places&&out[end-1]==L'0')--end;
        if(end==n-places)--end;
    }
    if(kilo)out[end++]=L'k';
    out[end]=0;
}
// Read only the plotted response. Its samples are uniformly spaced in log Hz.
// Band gain alone does not include the other filters or the preamp.
inline std::optional<double> plotted_gain(std::span<const double> curve,double hz) noexcept {
    if(curve.size()<2||!std::isfinite(hz)||hz<20||hz>20000)return {};
    const double at=std::clamp(std::log10(hz/20.)/3.,0.,1.)*(curve.size()-1);
    const auto i=std::min(static_cast<std::size_t>(at),curve.size()-2);
    if(!std::isfinite(curve[i])||!std::isfinite(curve[i+1]))return {};
    return std::lerp(curve[i],curve[i+1],at-i);
}
// Half of the selected filter's nominal dB gain, measured on the displayed
// response. Positions are fractions of the log axis. Clip shelves at the
// visible endpoints and never invent a width for flat or under-resolved EQ.
struct FilterSpan {
    double left{},right{};
    bool valid() const noexcept {return right>left;}
};
inline FilterSpan filter_span(std::span<const double> curve,double gain) noexcept {
    if(curve.size()<2||!std::isfinite(gain)||std::abs(gain)<.05)return {};
    const auto signed_distance=[&](double db){return (gain>0?db:-db)-.5*std::abs(gain);};
    if(!std::isfinite(curve[0]))return {};
    double previous=signed_distance(curve[0]),left=0,right=0;
    bool entered=previous>=0,exited=false;
    for(std::size_t i=1;i<curve.size();++i){
        if(!std::isfinite(curve[i]))return {};
        const double d=signed_distance(curve[i]);
        if((d>=0)!=(previous>=0)){
            const double at=(double(i-1)+previous/(previous-d))/double(curve.size()-1);
            if(d>=0){
                if(exited)return {};
                left=at;entered=true;
            }else {right=at;exited=true;}
        }
        previous=d;
    }
    if(!entered)return {};
    return {left,exited?right:1.};
}
struct StudioRect {int x,y,w,h;};
struct CurveProbe {
    double x,y,hz,db;
    bool operator==(const CurveProbe&) const = default;
};
// Drawing, native child placement and pointer input use the same logical units.
struct StudioLayout {
    int width,height;
    bool show_meters=true,graphic=false;
    // Test the space the full console would have with its menu attached.
    // The compact EQ panel gets the entire client area.
    int hidden_menu_height=0;
    bool curve_only=false,sidebar=true,band_panel=true,waterfall=false;
    bool minimal()const noexcept{return curve_only&&compact()&&!graphic;}
    bool compact() const noexcept{return !console().enabled();}
    ConsoleLayout console() const noexcept{return {width,height,show_meters,graphic,hidden_menu_height,sidebar,band_panel,waterfall};}
    StudioRect graph_panel()const noexcept{
        const auto p=console().panel();return {p.x,p.y,p.w,p.h};
    }
    bool curve_visible()const noexcept{return !compact()||!graphic;}
    // A single row needs 390 DIPs for tabs, commands and gaps, plus
    // 322 DIPs for the three keys. Move the keys together on small screens.
    bool stacked_legend()const noexcept{return compact()&&width<390+322;}
    bool zone_ruler()const noexcept{
        // The console deck already names the zone of the selected band.
        if(minimal()||!curve_visible()||stacked_legend()||!compact())return false;
        const auto p=graph_panel();
        const int end=compact()?p.y+p.h:console().bank().y;
        return p.w>=600&&end-p.y>=345;
    }
    GraphGeometry graph()const noexcept{
        if(!curve_visible())return {};
        if(minimal())return {16.,12.,double(width-16),double(height-12)};
        const auto p=graph_panel();
        if(!compact()){
            const auto c=console();const int end=c.fall().h?c.fall().y-4:c.bank().y-4;
            return {double(p.x+40),double(p.y+44),double(p.x+p.w-34),double(end-24)};
        }
        const int end=p.y+p.h;
        return {double(p.x+46),double(p.y+(stacked_legend()||zone_ruler()?84:62)),double(p.x+p.w-45),double(end-47)};
    }
    // User profiles need not be frequency-sorted. Compare projected centers
    // once per frame so a numbered handle cannot cover a neighboring point.
    std::array<bool,LJEQ_MAX_BANDS> numbered_handles(const ljeq_settings_v1& s,unsigned selected)const noexcept{
        std::array<bool,LJEQ_MAX_BANDS> visible{};
        const auto g=graph();
        if(minimal()||!g.valid()||s.count>LJEQ_MAX_BANDS)return visible;
        std::array<double,LJEQ_MAX_BANDS> centers{};
        for(unsigned i=0;i<s.count;++i)centers[i]=g.x(s.bands[i].hz);
        for(unsigned i=0;i<s.count;++i){
            const double gap=i==selected?21.:28.;
            visible[i]=true;
            for(unsigned j=0;j<s.count;++j)if(i!=j&&std::abs(centers[i]-centers[j])<gap){
                visible[i]=false;break;
            }
        }
        return visible;
    }
    StudioRect zone_cell(unsigned i)const noexcept{
        if(!zone_ruler()||i>=zone_names.size())return {};
        const auto g=graph();
        const int x=int(std::lround(g.x(zone_edges[i])));
        const int end=int(std::lround(g.x(zone_edges[i+1])));
        return {x,int(g.top)-31,end-x,23};
    }
    bool short_units()const noexcept{return compact()&&width<560;}
    int summary_width()const noexcept{
        const auto g=graph();
        // Reserve 104 DIPs for abbreviated units and 6 DIPs of separation.
        return std::clamp(int(g.right-g.left)-110,0,260);
    }
    // Inspect the already drawn combined response. Keep the hit corridor
    // small so travelling across empty graph space does not request frames.
    std::optional<CurveProbe> probe(std::span<const double> curve,double x,double y)const noexcept{
        const auto g=graph();
        if(minimal()||!g.valid()||!std::isfinite(x)||!std::isfinite(y)||
           x<g.left||x>g.right||y<g.top||y>g.bottom)return {};
        const auto hz=g.hz(x);
        const auto db=plotted_gain(curve,hz);
        if(!db||std::abs(g.y(*db)-y)>10.)return {};
        return CurveProbe{x,g.y(*db),hz,*db};
    }
    StudioRect probe_caption()const noexcept{
        const auto g=graph();
        if(minimal()||!g.valid())return {};
        const int available=int(g.right-g.left)-summary_width()-6;
        // The console keeps readouts inside the plot, above the response.
        if(!compact())return {int(g.left)+8,int(g.top)+6,std::clamp(available-16,0,348),21};
        return {int(g.left),int(g.bottom)+21,std::clamp(available,0,348),21};
    }
    // Lectura temporal en coordenadas lógicas. Dejar el nodo y el cursor libres
    // también en las esquinas de la vista compacta.
    StudioRect band_readout(double hz,double db) const noexcept {
        const auto g=graph();
        constexpr int h=28,gap=18,inset=4;
        const int w=minimal()?186:300;
        if(g.right-g.left<w+2*inset||g.bottom-g.top<2*(h+gap+inset))return {};
        const auto cx=static_cast<int>(std::lround(g.x(hz)));
        const auto cy=static_cast<int>(std::lround(g.y(db)));
        const int x=std::clamp(cx-w/2,int(g.left)+inset,int(g.right)-w-inset);
        const int y=cy-gap-h>=g.top+inset?cy-gap-h:cy+gap;
        return {x,y,w,h};
    }
    StudioRect graph_title()const noexcept{
        if(!curve_visible()||minimal())return {};
        const auto p=graph_panel();
        if(!compact()){
            const auto g=graph();
            return console().inspector_visible()?StudioRect{}:StudioRect{int(g.left)+8,int(g.top)+6,260,20};
        }
        if(stacked_legend())return {p.x,p.y+45,p.w,24};
        return {p.x+202,p.y+12,p.w-390,30};
    }
    StudioRect metric(unsigned i)const noexcept{
        const auto p=console().telemetry();
        if(!p.w||i>=console().readout_rows())return {};
        return {p.x,p.y+int(i)*17,p.w,17};
    }
    bool sparse_graph_labels()const noexcept{return graph_panel().w<720||graph().bottom-graph().top<222;}
    StudioRect inspector()const noexcept{
        const auto p=console().inspector();return {p.x,p.y,p.w,p.h};
    }
};
}
