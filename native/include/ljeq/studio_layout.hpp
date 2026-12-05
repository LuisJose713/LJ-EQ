#pragma once
#include <algorithm>
#include <ljeq/graph_geometry.hpp>
namespace ljeq {
struct StudioRect {int x,y,w,h;};
// Logical DIPs, not physical pixels. Large workspaces use a single
// horizontal filter bank; compact workspaces retain the two-row layout.
struct StudioLayout {
    int width,height;
    bool wide_bank() const noexcept {return width>=1920;}
    int bank_space() const noexcept {return wide_bank()?66:0;}
    int band_toolbar_y() const noexcept {return height-210+bank_space();}
    StudioRect graph_panel() const noexcept {return {20,82,width-326,height-302+bank_space()};}
    GraphGeometry graph() const noexcept {
        const auto r=graph_panel();
        return {double(r.x+46),double(r.y+97),double(r.x+r.w-43),double(r.y+r.h-41)};
    }
    StudioRect inspector() const noexcept {return {width-290,82,270,height-302+bank_space()};}
    StudioRect band(unsigned i,unsigned count) const noexcept {
        const unsigned columns=std::max(1u,wide_bank()?count:(count+1)/2);
        const int available=width-40, gap=8;
        const int stride=(available+gap)/static_cast<int>(columns);
        const int x=20+static_cast<int>(i%columns)*stride;
        const int y=height-179+bank_space()+static_cast<int>(i/columns)*66;
        return {x,y,stride-gap,58};
    }
};
}
