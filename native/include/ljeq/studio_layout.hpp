#pragma once
#include <algorithm>
namespace ljeq {
struct StudioRect {int x,y,w,h;};
// Client pixel layout; minimum supported client size 900 x 610.
struct StudioLayout {
    int width,height;
    StudioRect graph_panel() const noexcept {return {20,82,width-326,height-302};}
    StudioRect inspector() const noexcept {return {width-290,82,270,height-302};}
    StudioRect band(unsigned i,unsigned count) const noexcept {
        const unsigned columns=(count+1)/2;
        const int available=width-40, gap=8;
        const int stride=(available+gap)/static_cast<int>(columns);
        const int x=20+static_cast<int>(i%columns)*stride;
        const int y=height-179+static_cast<int>(i/columns)*66;
        return {x,y,stride-gap,58};
    }
};
}
