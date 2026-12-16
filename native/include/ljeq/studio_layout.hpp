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
    // Test the space the full console would have with its menu attached.
    // The compact curve itself gets the entire client area.
    int hidden_menu_height=0;
    bool compact() const noexcept{return !console().enabled();}
    ConsoleLayout console() const noexcept{return {width,height-hidden_menu_height,show_meters,graphic};}
    StudioRect graph_panel()const noexcept{
        if(compact())return {0,0,width,height};
        const auto p=console().panel();return {p.x,p.y,p.w,p.h};
    }
    GraphGeometry graph()const noexcept{
        const auto p=graph_panel();
        if(compact())return {12.,12.,double(width-12),double(height-12)};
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
    bool sparse_graph_labels()const noexcept{return graph_panel().w<720||graph().bottom-graph().top<222;}
    StudioRect inspector()const noexcept{
        const auto p=console().inspector();return {p.x,p.y,p.w,p.h};
    }
};
}
