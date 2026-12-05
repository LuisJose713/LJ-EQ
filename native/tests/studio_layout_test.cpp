#include <ljeq/studio_layout.hpp>
#include <stdexcept>
#include <iostream>
using namespace ljeq;
void check(bool b){if(!b)throw std::runtime_error("layout regression");}
bool intersects(StudioRect a,StudioRect b){return a.x<b.x+b.w&&b.x<a.x+a.w&&a.y<b.y+b.h&&b.y<a.y+a.h;}
int main(){
    for(int w:{900,1100,1440,2560})for(int h:{610,760,900,1440})for(unsigned count=5;count<=16;++count){
        StudioLayout l{w,h};auto g=l.graph_panel(),p=l.inspector();
        check(g.w>=574&&g.h>=308&&p.w==270&&!intersects(g,p));
        for(unsigned i=0;i<count;++i){auto a=l.band(i,count);check(a.w>=(count<=12?130:100)&&a.h==58&&a.x>=20&&a.x+a.w<=w-20&&a.y+a.h<=h-45&&!intersects(a,g)&&!intersects(a,p));for(unsigned j=0;j<i;++j)check(!intersects(a,l.band(j,count)));}
    }
    std::cout<<"OK: 192 layout combinations, 5-16 bands, no overlapping panels or cards\n";
}
