#include <ljeq/dpi_geometry.hpp>
#include <stdexcept>
#include <iostream>
using namespace ljeq;
void check(bool ok){if(!ok)throw std::runtime_error("DPI geometry regression");}
int main(){
    unsigned cases=0;
    for(unsigned dpi:{0u,96u,120u,144u,168u,192u,240u,288u}){
        DpiGeometry d{dpi};
        for(int v:{-250,-1,0,1,20,65,130,610,900,1280,2560}){
            check(std::abs(d.dip(d.px(v))-v)<=.5/d.factor()+1e-10);
            check(d.px(d.dip(v))==v);++cases;
        }
        for(int p:{900,1080,1920,2560,3840})check(d.extent(p)*d.factor()<=p+1e-10);
    }
    check(DpiGeometry{144}.px(900)==1350&&DpiGeometry{192}.px(610)==1220);
    check(response_samples(0)==601&&response_samples(420)==601);
    check(response_samples(1920)==1921&&response_samples(3840)==3841&&response_samples(7680)==4096);
    check(response_samples(1000)==response_samples(1010));
    check(response_samples(DpiGeometry{192}.px(1800))==3713);
    for(const auto physical:{1280.,1366.,1600.,1920.,2048.,2560.,3440.,3840.,5120.,6016.,7680.}){
        // Standard and Retina points represent the same physical width.
        for(double scale:{1.,2.,3.}){
            const double points=physical/scale;
            check(response_samples(points*scale)==response_samples(physical));
        }
    }
    for(unsigned hz:{24u,30u,50u,60u,75u,90u,100u,120u,144u,165u,180u,200u,240u})
        check(display_paint_hz(hz)==hz&&std::abs(display_paint_interval_ms(hz)*hz-1000.)<1e-9);
    check(display_paint_hz(0)==60&&display_paint_hz(1)==60&&display_paint_hz(360)==240);
    check(display_paint_interval_ms(120)<display_paint_interval_ms(60));
    std::cout<<"OK: "<<cases<<" signed coordinate round trips at eight DPI settings\n";
}
