#pragma once
#include <algorithm>
#include <array>
#include <optional>
#include <span>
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
// Read only the plotted response. Its samples are uniformly spaced in log Hz.
// Band gain alone does not include the other filters or the preamp.
inline std::optional<double> plotted_gain(std::span<const double> curve,double hz) noexcept {
    if(curve.size()<2||!std::isfinite(hz)||hz<20||hz>20000)return {};
    const double at=std::clamp(std::log10(hz/20.)/3.,0.,1.)*(curve.size()-1);
    const auto i=std::min(static_cast<std::size_t>(at),curve.size()-2);
    if(!std::isfinite(curve[i])||!std::isfinite(curve[i+1]))return {};
    return std::lerp(curve[i],curve[i+1],at-i);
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
    bool curve_only=false,sidebar=true,band_panel=true;
    bool minimal()const noexcept{return curve_only&&compact()&&!graphic;}
    bool compact() const noexcept{return !console().enabled();}
    ConsoleLayout console() const noexcept{return {width,height,show_meters,graphic,hidden_menu_height,sidebar,band_panel};}
    StudioRect graph_panel()const noexcept{
        const auto p=console().panel();return {p.x,p.y,p.w,p.h};
    }
    bool curve_visible()const noexcept{return !compact()||!graphic;}
    // A single row needs 390 DIPs for tabs, commands and gaps, plus
    // 322 DIPs for the three keys. Move the keys together on small screens.
    bool stacked_legend()const noexcept{return compact()&&width<390+322;}
    bool zone_ruler()const noexcept{
        if(minimal()||!curve_visible()||stacked_legend())return false;
        const auto p=graph_panel();
        const int end=compact()?p.y+p.h:console().bank().y;
        return p.w>=600&&end-p.y>=345;
    }
    GraphGeometry graph()const noexcept{
        if(!curve_visible())return {};
        if(minimal())return {16.,12.,double(width-16),double(height-12)};
        const auto p=graph_panel();
        const int end=compact()?p.y+p.h:console().bank().y;
        return {double(p.x+46),double(p.y+(stacked_legend()||zone_ruler()?84:62)),double(p.x+p.w-45),double(end-47)};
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
        if(stacked_legend())return {p.x,p.y+45,p.w,24};
        return {p.x+202,p.y+12,p.w-390,30};
    }
    StudioRect metric(unsigned i)const noexcept{
        const auto p=graph_panel();const int x=p.x+p.w*int(i)/6;
        return {x,console().footer().y-50,p.x+p.w*int(i+1)/6-x,46};
    }
    bool sparse_graph_labels()const noexcept{return graph_panel().w<720||graph().bottom-graph().top<222;}
    StudioRect inspector()const noexcept{
        const auto p=console().inspector();return {p.x,p.y,p.w,p.h};
    }
};
}
