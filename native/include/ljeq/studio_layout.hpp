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
    // Inspection takes the existing graph area. Keep the band bank,
    // parameter editor and global meters in their normal positions.
    StudioRect analysis_button(unsigned index)const noexcept{
        if(compact()||index>=8)return {};
        const auto p=graph_panel();
        const bool full=p.w>=790;
        if(index==7&&!full)return {};
        constexpr int widths[]{30,30,43,54,54,54,74,109};
        const int gap=full?7:4;
        const int available=p.w-202-12;
        const int count=full?8:7;
        int sum=gap*(count-1);
        for(int i=0;i<count;++i)sum+=widths[i];
        const int extra=std::clamp((available-sum)/count,0,22);
        int x=p.x+p.w-12-sum-extra*count;
        for(unsigned i=0;i<index;++i)x+=widths[i]+extra+gap;
        return {x,p.y+10,widths[index]+extra,34};
    }
    StudioRect analysis_plot()const noexcept{
        const auto p=graph_panel();
        if(compact())return {p.x+42,p.y+9,p.w-66,p.h-62};
        const int h=console().bank().y-p.y-129;
        const int side=show_meters&&p.w>=810&&h>=222?225:0;
        return {p.x+48,p.y+62,p.w-75-side,h};
    }
    bool analysis_gauges()const noexcept{
        return !compact()&&analysis_plot().w<graph_panel().w-75;
    }
    double analysis_cursor(double x,double y)const noexcept{
        const auto r=analysis_plot();
        if(r.w<=0||r.h<=0||x<r.x||x>r.x+r.w||y<r.y||y>r.y+r.h)return -1.;
        return (x-r.x)/r.w;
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
