#pragma once
#include <algorithm>
#include <ljeq/console_layout.hpp>
#include <ljeq/graph_geometry.hpp>
namespace ljeq {
struct StudioRect {int x,y,w,h;};
// Drawing, native child placement and pointer input use the same logical units.
struct StudioLayout {
    int width,height;
    bool show_meters=true,graphic=false;
    bool compact() const noexcept{return !console().enabled();}
    ConsoleLayout console() const noexcept{return {width,height,show_meters,graphic};}
    StudioRect compact_profile() const noexcept{return {studio_header_inset,10,width-2*studio_header_inset,440};}
    StudioRect graph_panel()const noexcept{
        if(compact())return {0,50,width,height-50};
        const auto p=console().panel();return {p.x,p.y,p.w,p.h};
    }
    GraphGeometry graph()const noexcept{
        const auto p=graph_panel();
        if(compact())return {12.,62.,double(width-12),double(height-12)};
        return {double(p.x+46),double(p.y+62),double(p.x+p.w-45),double(console().bank().y-47)};
    }
    // Lectura temporal en coordenadas lógicas. Dejar el nodo y el cursor libres
    // también en las esquinas de la vista compacta.
    StudioRect band_readout(double hz,double db) const noexcept {
        const auto g=graph();
        constexpr int w=164,h=28,gap=18,inset=4;
        if(g.right-g.left<w+2*inset||g.bottom-g.top<2*(h+gap+inset))return {};
        const auto cx=static_cast<int>(std::lround(g.x(hz)));
        const auto cy=static_cast<int>(std::lround(g.y(db)));
        const int x=std::clamp(cx-w/2,int(g.left)+inset,int(g.right)-w-inset);
        const int y=cy-gap-h>=g.top+inset?cy-gap-h:cy+gap;
        return {x,y,w,h};
    }
    StudioRect graph_title()const noexcept{
        const auto p=graph_panel();return {p.x+202,p.y+12,p.w-390,30};
    }
    StudioRect metric(unsigned i)const noexcept{
        const auto p=graph_panel();const int x=p.x+p.w*int(i)/6;
        return {x,console().footer().y-50,p.x+p.w*int(i+1)/6-x,46};
    }
    bool analysis_at(double x,double y)const noexcept{
        if(compact()||!show_meters)return false;
        const auto inside=[&](auto r){return x>=r.x&&x<r.x+r.w&&y>=r.y&&y<r.y+r.h;};
        if(inside(console().meter()))return true;
        for(unsigned i=0;i<6;++i)if(inside(metric(i)))return true;
        return false;
    }
    bool sparse_graph_labels()const noexcept{return graph_panel().w<720||graph().bottom-graph().top<222;}
    StudioRect inspector()const noexcept{
        const auto p=console().inspector();return {p.x,p.y,p.w,p.h};
    }
};
}
