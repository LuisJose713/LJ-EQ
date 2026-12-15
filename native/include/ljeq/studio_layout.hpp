#pragma once
#include <algorithm>
#include <ljeq/console_layout.hpp>
#include <ljeq/graph_geometry.hpp>
namespace ljeq {
struct StudioRect {int x,y,w,h;};
// Drawing, native child placement and pointer input use the same logical units.
struct StudioLayout {
    int width,height;
    bool show_meters=true;
    bool compact() const noexcept{return width<900||height<610;}
    ConsoleLayout console() const noexcept{return {width,height,show_meters};}
    StudioRect compact_profile() const noexcept{return {studio_header_inset,10,width-2*studio_header_inset,440};}
    int band_toolbar_y() const noexcept {return height-78;}
    StudioRect graph_panel() const noexcept {if(console().enabled()){const auto r=console().panel();return {r.x,r.y,r.w,r.h};}return compact()?StudioRect{studio_margin,50,width-2*studio_margin,height-50-studio_margin}:StudioRect{studio_margin,studio_workspace_top,width-2*studio_margin-270-studio_panel_gap,height-92-studio_workspace_top};}
    GraphGeometry graph() const noexcept {
        const auto r=graph_panel();
        if(compact())return {double(r.x+12),double(r.y+12),double(r.x+r.w-12),double(r.y+r.h-12)};
        return {double(r.x+46),double(r.y+(console().enabled()?60:97)),double(r.x+r.w-43),double(console().enabled()?console().bank().y-46:r.y+r.h-41)};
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
    StudioRect graph_title() const noexcept {
        const auto r=graph_panel();return {r.x+16,r.y+(console().enabled()?11:8),std::min(202,r.w-292),26};
    }
    StudioRect graph_action(bool test) const noexcept {
        const auto r=graph_panel();return {r.x+r.w-(test?140:270),r.y+(console().enabled()?9:8),124,console().enabled()?30:26};
    }
    StudioRect graph_source() const noexcept {
        if(console().enabled())return {268,28,width-930,20};
        const auto r=graph_panel();return {r.x+250,r.y+8,std::max(0,r.w-534),26};
    }
    int graph_header_rule() const noexcept {return graph_panel().y+(console().enabled()?48:39);}
    StudioRect metric(unsigned i) const noexcept {
        const auto r=graph_panel();
        if(console().enabled()){
            const int start=r.x+220,span=r.w-220-282;
            const int x=start+span*int(i)/6;
            return {x,r.y+2,start+span*int(i+1)/6-x-4,44};
        }
        const int left=r.x+14+(r.w-28)*static_cast<int>(i)/6;
        const int right=r.x+14+(r.w-28)*static_cast<int>(i+1)/6;
        return {left,r.y+45,right-left-6,43};
    }
    bool sparse_graph_labels() const noexcept {return graph_panel().w<720||graph().bottom-graph().top<222;}
    StudioRect inspector() const noexcept {if(console().enabled()){const auto r=console().inspector();return {r.x,r.y,r.w,r.h};}return {width-studio_margin-270,studio_workspace_top,270,height-92-studio_workspace_top};}

};
}
