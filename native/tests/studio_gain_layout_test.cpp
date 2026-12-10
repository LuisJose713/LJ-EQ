#include <ljeq/studio_gain_layout.hpp>
#include <iostream>
#include <stdexcept>
using namespace ljeq;
bool contains(GainStrip a,GainStrip b){return b.w>0&&b.h>0&&b.x>=a.x&&b.y>=a.y&&b.x+b.w<=a.x+a.w&&b.y+b.h<=a.y+a.h;}
bool overlaps(GainStrip a,GainStrip b){return a.x<b.x+b.w&&b.x<a.x+a.w&&a.y<b.y+b.h&&b.y<a.y+a.h;}
int main(){unsigned checks=0;auto check=[&](bool ok){if(!ok)throw std::runtime_error("gain layout");++checks;};
    for(int w=420;w<=7680;w+=10){
        auto c=studio_gain_layout(w,true);GainStrip top{0,0,w,50};
        check(contains(top,c.profile));check(contains(top,c.fader));check(contains(top,c.value));
        check(!overlaps(c.profile,c.fader));check(!overlaps(c.fader,c.value));
        if(w>=900){auto f=studio_gain_layout(w,false);GainStrip inspector{w-studio_margin-270,studio_workspace_top,270,436};
            check(contains(inspector,f.section));check(contains(f.section,f.fader));check(contains(f.section,f.value));
            check(!overlaps(f.fader,f.value));check(f.editor_y>=f.section.y+f.section.h);
            check(f.editor_y+224+19<=inspector.y+inspector.h);
        }
    }
    std::cout<<"PASS: "<<checks<<" studio gain geometry checks\n";
}
