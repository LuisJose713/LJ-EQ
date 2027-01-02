#include <ljeq/damage_grid.hpp>
#include <iostream>
#include <stdexcept>
#include <vector>
using namespace ljeq::damage;
namespace {
void check(bool ok,const char* what){if(!ok)throw std::runtime_error(what);}
bool covers(const std::vector<Area>& areas,const Area& a){
    for(const auto& r:areas)if(r.left<=a.left&&r.top<=a.top&&r.right>=a.right&&r.bottom>=a.bottom)return true;
    return false;
}
}
int main(){
    try{
        Grid g;
        const Area all{0,0,1000,600};
        check(g.ensure(1000,600,40)&&!g.ensure(1000,600,40),"size is remembered");
        const auto record=[&](int x,unsigned colour,float bump=0){
            g.begin(5);
            g.add({0,0,1000,600},mix(Key(1),1u));
            g.add({x,100,x+30,130},mix(Key(2),colour));
            std::vector<Grid::Point> line;
            for(int i=0;i<=1000;i+=5)line.push_back({float(i),400.f+(i>=500&&i<=540?bump:0.f)});
            g.add_path(line,false,2,all,Key(9));
        };
        record(200,7);
        auto changed=g.changed(g.scene,all,0);
        check(changed.size()==1&&changed[0]==all,"an unknown surface is drawn whole");
        g.accept(g.scene,all);
        record(200,7);
        check(g.changed(g.scene,all,0).empty(),"the same picture needs nothing");
        record(200,8);
        changed=g.changed(g.scene,all,0);
        check(changed.size()==1&&covers(changed,{200,100,230,130})&&changed[0].size()<=80*80,"a new colour stays local");
        g.accept(g.scene,all);
        // A moved object damages the place it left and the one it reaches.
        record(700,8);
        changed=g.changed(g.scene,all,0);
        check(changed.size()==2&&covers(changed,{200,100,230,130})&&covers(changed,{700,100,730,130}),"old and new place");
        check(g.changed(g.scene,all,100000000).size()==1,"expensive rectangles are joined");
        check(g.changed(g.scene,{0,0,400,600},0).size()==1,"only the asked part");
        g.accept(g.scene,all);
        // A local bump of a long line does not touch its far ends.
        record(700,8,-60);
        changed=g.changed(g.scene,all,0);
        check(!changed.empty()&&covers(changed,{505,340,535,400}),"the moved part of a line");
        for(const auto& r:changed)check(r.left>=440&&r.right<=600,"the rest of the line stays");
        // Invisible movements do not count.
        g.accept(g.scene,all);record(700,8,-60.001f);
        check(g.changed(g.scene,all,0).empty(),"movement below a fraction of a pixel");
        // A closed shape covers what lies between its edges.
        const std::vector<Grid::Point> box{{100,50},{300,50},{300,500},{100,500}};
        g.add_path(box,true,0,all,Key(3));
        changed=g.changed(g.scene,all,0);
        check(covers(changed,{100,50,300,500}),"the inside of a shape");
        g.accept(g.scene,all);
        g.forget({0,0,80,80});
        check(covers(g.changed(g.scene,all,0),{0,0,80,80}),"forgotten tiles are drawn again");
        check(g.fingerprint({0,0,400,400})!=g.fingerprint({400,0,800,400}),"fingerprints tell areas apart");
        // Commands outside the window are harmless.
        g.add({-500,-500,-10,-10},1);g.add({5000,0,6000,10},1);g.add({-10,-10,2000,2000},1);
        g.add_path(box,true,0,{},Key(3));
        check(g.ensure(90,70,40),"new size");g.begin(5);
        check(g.changed(g.window,{0,0,90,70},0).size()==1,"edge tiles are cut to the window");
        check(g.changed(g.window,{0,0,90,70},0)[0]==Area{0,0,90,70},"size of the edge tiles");
        std::cout<<"OK: damaged tiles\n";
        return 0;
    }catch(const std::exception& e){std::cerr<<"FAIL: "<<e.what()<<'\n';return 1;}
}
