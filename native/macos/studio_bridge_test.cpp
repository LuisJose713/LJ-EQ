#include "studio_bridge.h"
#include <array>
#include <cmath>
#include <stdexcept>
#include <iostream>
#include <limits>
#include <memory>
#include <string>
void check_impl(bool ok,int line){if(!ok)throw std::runtime_error("macOS Studio bridge regression at line "+std::to_string(line));}
#define check(...) check_impl((__VA_ARGS__),__LINE__)
static void check_graph_editing(){
    const double invalid=std::numeric_limits<double>::quiet_NaN();
    check(ljstudio_dial_drag(500,-36,0)==700&&ljstudio_dial_drag(500,36,0)==300);
    check(ljstudio_dial_drag(500,-36,1)==536&&ljstudio_dial_drag(500,36,1)==464);
    check(ljstudio_dial_drag(500,-2.5,0)==514&&ljstudio_dial_drag(500,0,1)==500);
    check(ljstudio_dial_drag(0,1000,1)==0&&ljstudio_dial_drag(999,-10,0)==1000);
    check(ljstudio_dial_drag(-1,0,0)==-1&&ljstudio_dial_drag(0,invalid,0)==-1);
    const auto p=ljstudio_graph_plot(800,388);
    check(ljstudio_graph_drag_gain(p,1,-30,0)==7);
    check(ljstudio_graph_drag_gain(p,1,-30,1)==2.2);
    check(ljstudio_graph_drag_gain(p,1,30,1)==-0.2);
    check(ljstudio_graph_drag_gain(p,-1.234,0,1)==-1.234);
    check(std::isnan(ljstudio_graph_drag_gain(p,-1.234,invalid,1)));
    check(ljstudio_graph_drag_gain(p,23,-200,0)==24&&ljstudio_graph_drag_gain(p,-23,200,0)==-24);

    std::unique_ptr<LJStudio,decltype(&ljstudio_destroy)> editor(ljstudio_create(),ljstudio_destroy);
    auto* s=editor.get();
    check(s&&ljstudio_preset(s,0,2)&&ljstudio_set_domain(s,1));
    ljstudio_clear_history(s);
    std::array<double,4096> db{},phase{},ref{},angle{};
    const auto compare=[&](uint32_t rate,uint32_t n,bool with_phase){
        check(ljstudio_render_curve(s,rate,db.data(),with_phase?phase.data():nullptr,n));
        check(ljstudio_curve_at_rate(s,rate,ref.data(),angle.data(),n));
        for(unsigned i=0;i<n;++i){
            check(std::abs(db[i]-ref[i])<1e-10);
            if(with_phase)check(std::abs(std::remainder(phase[i]-angle[i],360.))<1e-9);
        }
    };
    LJBand b{};
    check(ljstudio_get(s,4,&b));
    const double start=b.gain;
    compare(48000,601,false);
    for(double dy:{-10.,-20.,-30.}){
        b.gain=ljstudio_graph_drag_gain(p,start,dy,1);
        check(ljstudio_set_grouped(s,4,b,dy == -10.0 ? 1 : 0));
        compare(48000,601,dy!=-20.);
    }
    const double end=b.gain;
    check(end!=start&&ljstudio_undo(s)&&!ljstudio_can_undo(s));
    check(ljstudio_get(s,4,&b)&&b.gain==start);
    compare(48000,601,true);
    check(ljstudio_redo(s)&&ljstudio_get(s,4,&b)&&b.gain==end);
    compare(48000,601,true);
    check(ljstudio_select_domain(s,1));
    compare(48000,601,true);
    compare(44100,4096,false);
    compare(192000,4096,true);
    ljstudio_release_curve_cache(s);
    compare(192000,4096,true);
    check(ljstudio_set_bypass(s,1));
    compare(192000,4096,true);
    check(!ljstudio_render_curve(s,48000,db.data(),db.data(),601));
    check(!ljstudio_render_curve(s,48000,db.data(),nullptr,4097));
    check(!ljstudio_render_curve(nullptr,48000,db.data(),nullptr,601));
}
static void check_session_and_preamp(){
    std::unique_ptr<LJStudio,decltype(&ljstudio_destroy)> owner(ljstudio_create(),ljstudio_destroy);
    auto* s=owner.get();
    check(s&&ljstudio_select_band(s,3)&&!ljstudio_select_band(s,16)&&!ljstudio_can_undo(s));
    check(ljstudio_set_domain(s,1)&&ljstudio_select_domain(s,1)&&ljstudio_selected(s)==3);
    check(ljstudio_select_band(s,14)&&ljstudio_select_domain(s,0)&&ljstudio_selected(s)==3);
    check(ljstudio_select_domain(s,1)&&ljstudio_selected(s)==14);
    std::array<char,16384> bytes{};
    const auto n=ljstudio_export(s,bytes.data(),bytes.size());
    check(n&&ljstudio_reset(s)&&ljstudio_import(s,bytes.data(),n));
    check(ljstudio_active(s)==1&&ljstudio_selected(s)==14);
    check(ljstudio_select_domain(s,0)&&ljstudio_selected(s)==3);
    check(ljstudio_set_domain(s,2)&&ljstudio_select_domain(s,1)&&ljstudio_selected(s)==14);
    check(ljstudio_set_domain(s,0)&&ljstudio_selected(s)==3);
    LJBand band{};
    check(ljstudio_get(s,3,&band));
    band.hz=1000;band.gain=24;
    check(ljstudio_set(s,3,band)&&ljstudio_set(s,4,band));
    ljstudio_clear_history(s);
    LJPreampResult result{};
    check(ljstudio_auto_preamp(s,96000,&result)&&result.limited&&result.changed&&result.preamp_db==-24);
    check(ljstudio_auto_preamp(s,96000,&result)&&result.limited&&!result.changed);
    std::array<double,601> db{};
    check(ljstudio_render_curve(s,96000,db.data(),nullptr,db.size()));
    const auto readout=ljstudio_curve_readout(s,db.data(),db.size());
    check(readout.valid&&readout.limited&&readout.boost&&readout.peak_db>23.9);
    check(ljstudio_select_band(s,7)&&ljstudio_undo(s)&&!ljstudio_can_undo(s));
    check(ljstudio_selected(s)==3&&ljstudio_preamp(s)==0);
    check(ljstudio_redo(s)&&ljstudio_selected(s)==7&&ljstudio_preamp(s)==-24);
    check(ljstudio_set_bypass(s,1)&&!ljstudio_auto_preamp(s,96000,&result));
    check(!ljstudio_curve_readout(s,db.data(),db.size()).valid);
    check(ljstudio_reset(s)&&ljstudio_auto_preamp(s,48000,&result)&&!result.limited&&result.preamp_db==-1);
    check(!ljstudio_auto_preamp(s,48000,nullptr)&&!ljstudio_auto_preamp(s,384000,&result));
}
static void check_workspace(){
    std::unique_ptr<LJStudio,decltype(&ljstudio_destroy)> editor(ljstudio_create(),ljstudio_destroy);
    auto* s=editor.get();
    std::array<double,513> part{},sum{},total{};
    const auto n=part.size();
    check(s&&ljstudio_select_band(s,15)&&ljstudio_set_preamp(s,-5.25));
    for(unsigned i:{0u,6u,15u}){
        LJBand b{};check(ljstudio_get(s,i,&b));
        b.gain=i==6?-2.75:3.5;check(ljstudio_set(s,i,b));
    }
    ljstudio_clear_history(s);
    for(unsigned rate:{44100u,48000u,96000u,192000u}){
        check(ljstudio_render_curve(s,rate,total.data(),nullptr,n));
        sum.fill(ljstudio_preamp(s));
        for(unsigned j=0;j<16;++j){
            check(ljstudio_band_curve(s,rate,j,part.data(),n));
            for(unsigned i=0;i<n;++i)sum[i]+=part[i];
        }
        for(unsigned i=0;i<n;++i)check(std::abs(sum[i]-total[i])<1e-9);
    }
    check(!ljstudio_band_curve(nullptr,48000,0,part.data(),n));
    check(!ljstudio_band_curve(s,48000,0,nullptr,n));
    check(!ljstudio_band_curve(s,48000,16,part.data(),n));
    check(!ljstudio_band_curve(s,384000,1,part.data(),n));
    for(unsigned size:{0u,1u,4097u})check(!ljstudio_band_curve(s,48000,0,part.data(),size));
    check(!ljstudio_resize_bands(s,4)&&!ljstudio_resize_bands(s,17)&&ljstudio_resize_bands(s,16));
    check(!ljstudio_can_undo(s)&&ljstudio_selected(s)==15);
    check(ljstudio_set_bypass(s,1)&&!ljstudio_band_curve(s,48000,0,part.data(),n)&&ljstudio_undo(s));
    LJBand b{};check(ljstudio_get(s,0,&b));b.enabled=0;
    check(ljstudio_set(s,0,b)&&!ljstudio_band_curve(s,48000,0,part.data(),n)&&ljstudio_undo(s));
    for(unsigned domain:{1u,2u}){
        check(ljstudio_set_domain(s,domain)&&ljstudio_select_domain(s,1));
        check(ljstudio_resize_bands(s,5)&&ljstudio_selected(s)==4&&ljstudio_count(s)==5);
        check(ljstudio_preamp(s)==-5.25&&ljstudio_get(s,0,&b)&&b.gain==3.5);
        std::array<char,65536> data{};
        check(ljstudio_export(s,data.data(),data.size())>0);
        check(ljstudio_undo(s)&&ljstudio_count(s)==16&&ljstudio_selected(s)==15);
        check(ljstudio_redo(s)&&ljstudio_count(s)==5&&ljstudio_selected(s)==4);
        check(ljstudio_resize_bands(s,16)&&ljstudio_get(s,15,&b)&&b.gain==0);
        check(ljstudio_select_domain(s,0)&&ljstudio_selected(s)==15&&ljstudio_get(s,15,&b)&&b.gain==3.5);
        check(ljstudio_set_domain(s,0));
    }
    std::unique_ptr<LJHiFiWorkspace,decltype(&ljhifi_destroy)> workspace(ljhifi_create(),ljhifi_destroy);
    auto* h=workspace.get();
    check(h&&!ljhifi_render_curve(nullptr,total.data(),n)&&!ljhifi_render_curve(h,nullptr,n));
    for(unsigned size:{0u,1u,4097u})check(!ljhifi_render_curve(h,total.data(),size));
    check(ljhifi_select_mode(h,5)&&ljhifi_select_role(h,0)&&ljhifi_select_band(h,5));
    const auto token=ljhifi_epoch(h);
    check(ljhifi_render_curve(h,total.data(),n)&&ljhifi_epoch(h)==token&&!ljhifi_dirty(h));
    check(ljhifi_edit(h,token,5,-4)&&ljhifi_render_curve(h,part.data(),n));
    for(unsigned i=0;i<n;++i)check(std::abs(part[i]-total[i]+4)<1e-9);
    check(ljhifi_edit(h,token,0,6)&&ljhifi_render_curve(h,part.data(),n));
    check(ljhifi_epoch(h)==token&&ljhifi_dirty(h));
    check(ljhifi_edit(h,token,6,1)&&ljhifi_render_curve(h,sum.data(),n));
    for(double db:sum)check(std::abs(db)<1e-10);
    check(ljhifi_edit(h,token,6,0));
    for(unsigned role=1;role<=6;++role){
        check(ljhifi_select_role(h,role)&&ljhifi_render_curve(h,sum.data(),n));
        check(ljhifi_preamp(h)==0&&sum!=part);
    }
    check(ljhifi_select_role(h,0)&&ljhifi_render_curve(h,sum.data(),n)&&sum==part);
    ljhifi_release_curve_cache(h);
    std::array<double,4096> retina{};
    check(ljhifi_render_curve(h,retina.data(),retina.size()));
    check(std::abs(retina.front()-part.front())<1e-9&&std::abs(retina.back()-part.back())<1e-9);
    check(ljhifi_render_curve(h,sum.data(),n)&&sum==part);
    check(ljstudio_band_curve(s,192000,15,retina.data(),retina.size()));
    for(double db:retina)check(std::isfinite(db));
}
static void check_reference_display(){
    std::unique_ptr<LJStudio,decltype(&ljstudio_destroy)> editor(ljstudio_create(),ljstudio_destroy);
    auto* s=editor.get();
    std::array<double,601> a{},b{},saved{};
    uint32_t domain=0,active=0;
    const auto read=[&](){return ljstudio_reference_curve(s,96000,a.data(),a.size(),&domain,&active);};
    check(s&&!read()&&ljstudio_set_domain(s,2)&&ljstudio_select_domain(s,1));
    check(ljstudio_preset(s,0,4)&&ljstudio_curve_at_rate(s,96000,saved.data(),nullptr,saved.size()));
    check(ljstudio_store_reference(s)&&ljstudio_select_domain(s,0));
    check(ljstudio_curve_at_rate(s,96000,b.data(),nullptr,b.size())&&b!=saved);
    ljstudio_clear_history(s);
    check(read()&&domain==2&&active==1&&a==saved&&!ljstudio_can_undo(s)&&ljstudio_active(s)==0);
    check(!ljstudio_reference_curve(s,8000,a.data(),a.size(),&domain,&active));
    check(!ljstudio_reference_curve(s,96000,nullptr,a.size(),&domain,&active));
    check(ljstudio_compare_reference(s)&&read()&&domain==2&&active==0&&a==b);
}
static void check_stereo_diagram(){
    std::array<double,4> g{};
    const auto matrix=[&](unsigned mode,int balance,unsigned width){
        return ljstudio_stereo_matrix(mode,balance,width,g.data(),g.size());
    };
    check(!matrix(5,0,100)&&!matrix(0,-101,100)&&!matrix(0,0,151));
    check(!ljstudio_stereo_matrix(0,0,100,nullptr,4)&&!ljstudio_stereo_matrix(0,0,100,g.data(),3));
    check(matrix(0,0,100)&&g==std::array<double,4>{1,0,0,1});
    check(matrix(0,0,0)&&g==std::array<double,4>{.5,.5,.5,.5});
    check(matrix(1,0,100)&&g==std::array<double,4>{.5,.5,.5,.5});
    check(matrix(2,-50,100)&&g==std::array<double,4>{1,0,.5,0});
    check(matrix(3,100,100)&&g==std::array<double,4>{0,0,0,1});
    check(matrix(4,0,100)&&g==std::array<double,4>{0,1,1,0});
    check(matrix(0,0,150)&&g[1]<0&&g[1]==g[2]&&std::abs(g[0]-g[1]-1)<1e-12);
}
static void check_reference_pcm(){
    std::unique_ptr<LJStudio,decltype(&ljstudio_destroy)> editor(ljstudio_create(),ljstudio_destroy);
    auto* s=editor.get();
    check(s);
    std::array<char,16384> bytes{},after{};
    std::array<float,301> fft{},flat{};
    LJReferenceMeters result{};
    const auto size=ljstudio_export(s,bytes.data(),bytes.size());
    check(size&&!ljstudio_reference_pcm(nullptr,size,&result,fft.data(),fft.size()));
    check(!ljstudio_reference_pcm(bytes.data(),3,&result,fft.data(),fft.size()));
    check(!ljstudio_reference_pcm(bytes.data(),size,nullptr,fft.data(),fft.size()));
    check(!ljstudio_reference_pcm(bytes.data(),size,&result,nullptr,fft.size()));
    for(unsigned n:{0u,1u,4097u})check(!ljstudio_reference_pcm(bytes.data(),size,&result,fft.data(),n));
    check(ljstudio_reference_pcm(bytes.data(),size,&result,flat.data(),flat.size()));
    check(!ljstudio_can_undo(s)&&ljstudio_export(s,after.data(),after.size())==size&&after==bytes);
    check((result.flags&15)==15&&result.rms<result.peak_l&&result.peak_l<0);
    check(std::abs(result.peak_r-result.peak_l-20*std::log10(.8))<.002);
    for(float db:flat)check(std::isfinite(db)&&db>=-100&&db<=0);
    const auto index=[](double hz){return static_cast<unsigned>(std::round(100*std::log10(hz/20)));};
    check(flat[index(80)]>-40&&flat[index(997)]>-34&&flat[index(6000)]>-65);
    const auto initial=result;
    const auto run=[&](){
        const auto n=ljstudio_export(s,bytes.data(),bytes.size());
        check(n&&ljstudio_reference_pcm(bytes.data(),n,&result,fft.data(),fft.size()));
    };
    check(ljstudio_set_preamp(s,-6));run();
    check(std::abs(result.peak_l-initial.peak_l+6)<.01&&std::abs(result.integrated-initial.integrated+6)<.01);
    check(std::abs(fft[index(997)]-flat[index(997)]+6)<.01);
    check(ljstudio_set_bypass(s,1));run();check(fft==flat);
    check(ljstudio_set_bypass(s,0)&&ljstudio_set_domain(s,1)&&ljstudio_select_domain(s,1)&&ljstudio_set_preamp(s,-12));
    run();check(std::abs(result.peak_r-initial.peak_r+12)<.01&&std::abs(result.peak_l-initial.peak_l+6)<.01);
    check(ljstudio_set_domain(s,2)&&ljstudio_select_domain(s,0));run();
    check(ljstudio_dynamic_set(s,0,{997,1,-60,-9,10,100,1}));
    auto before=fft;run();check(fft[index(997)]<before[index(997)]-4);
}
int main(){
    check_reference_display();
    check_stereo_diagram();
    check_reference_pcm();
    check_workspace();
    check_session_and_preamp();
    check_graph_editing();
    std::unique_ptr<LJStudio,decltype(&ljstudio_destroy)> a(ljstudio_create(),ljstudio_destroy),b(ljstudio_create(),ljstudio_destroy);
    check(a&&b&&ljstudio_count(a.get())==16);
    LJBand band{};check(ljstudio_get(a.get(),7,&band));band.gain=-7.5;band.hz=1000;band.q=2;
    check(ljstudio_set(a.get(),7,band));auto invalid=band;invalid.q=-1;
    check(!ljstudio_set(a.get(),7,invalid));LJBand got{};check(ljstudio_get(a.get(),7,&got)&&got.q==2);
    check(ljstudio_set_preamp(a.get(),-3));std::array<double,601> curve{};check(ljstudio_curve(a.get(),curve.data(),curve.size()));
    for(double db:curve)check(std::isfinite(db));
    check(ljstudio_curve_samples(1920)==1921&&ljstudio_curve_samples(3840)==3841&&ljstudio_curve_samples(7680)==4096);
    std::array<double,4096> uhd{};check(ljstudio_curve(a.get(),uhd.data(),uhd.size()));
    check(std::abs(uhd.front()-curve.front())<1e-9&&std::abs(uhd.back()-curve.back())<1e-9);
    for(double db:uhd)check(std::isfinite(db));
    const auto displayA=ljstudio_curve_samples(960*2.);
    const auto displayB=ljstudio_curve_samples(1920*1.);
    check(displayA==displayB&&displayA==1921);
    check(ljstudio_curve_samples(2560*2.)==4096);
    for(double w:{420.,960.,1920.,3840.,6016.})for(double h:{150.,290.,1080.,2160.}){
        const auto p=ljstudio_graph_plot(w,h);
        check(p.left==14&&p.right==w-14&&p.top==14&&p.bottom==h-14);
        check(std::abs(ljstudio_graph_x(p,20)-p.left)<1e-9);
        check(std::abs(ljstudio_graph_x(p,20000)-p.right)<1e-9);
        check(std::abs(ljstudio_graph_y(p,0)-h/2)<1e-9);
        check(std::abs(ljstudio_graph_y(p,36)-p.top)<1e-9);
        check(std::abs(ljstudio_graph_y(p,-36)-p.bottom)<1e-9);
        check(std::abs(ljstudio_graph_drag_delta(p,(p.bottom-p.top)/6)-12)<1e-9);
    }
    const auto invalid_plot=ljstudio_graph_plot(20,20);
    check(ljstudio_graph_drag_delta(invalid_plot,10)==0);
    std::array<char,16384> bytes{},again{};auto n=ljstudio_export(a.get(),bytes.data(),bytes.size());
    check(n&&ljstudio_import(b.get(),bytes.data(),n));check(ljstudio_export(b.get(),again.data(),again.size())==n);
    check(std::equal(bytes.begin(),bytes.begin()+n,again.begin()));
    check(!ljstudio_import(b.get(),"invalid",7)&&ljstudio_preamp(b.get())==-3);
    check(ljstudio_set_domain(b.get(),1)&&ljstudio_domain(b.get())==1);
    check(ljstudio_set_preamp(b.get(),-6));
    check(ljstudio_select_domain(b.get(),1)&&ljstudio_preamp(b.get())==-3);
    check(ljstudio_set_preamp(b.get(),-12));
    check(ljstudio_select_domain(b.get(),0)&&ljstudio_preamp(b.get())==-6);
    check(!ljstudio_select_domain(b.get(),2)&&ljstudio_active(b.get())==0);
    n=ljstudio_export(b.get(),bytes.data(),bytes.size());
    check(n&&ljstudio_import(a.get(),bytes.data(),n)&&ljstudio_domain(a.get())==1);
    check(ljstudio_select_domain(a.get(),1)&&ljstudio_preamp(a.get())==-12);
    check(ljstudio_set_domain(a.get(),2)&&ljstudio_active(a.get())==0);
    check(ljstudio_select_domain(a.get(),1)&&ljstudio_preamp(a.get())==-12);
    check(ljstudio_set_domain(a.get(),0)&&!ljstudio_select_domain(a.get(),1));
    check(ljstudio_reset(b.get())&&ljstudio_count(b.get())==16&&ljstudio_preamp(b.get())==0);
    LJDynamicBand dynamic{};check(ljstudio_dynamic_get(b.get(),7,&dynamic)&&dynamic.enabled==0);
    dynamic.enabled=1;dynamic.hz=1000;dynamic.threshold=-40;dynamic.range=-12;
    check(ljstudio_dynamic_set(b.get(),7,dynamic));auto bad=dynamic;bad.attack=0;
    check(!ljstudio_dynamic_set(b.get(),7,bad));
    n=ljstudio_export(b.get(),bytes.data(),bytes.size());
    check(n&&ljstudio_import(a.get(),bytes.data(),n));
    LJDynamicBand read{};check(ljstudio_dynamic_get(a.get(),7,&read)&&read.enabled==1&&read.range==-12&&read.threshold==-40);
    check(ljstudio_preset_count(0)==13&&ljstudio_preset_count(1)==6&&ljstudio_preset_count(2)==0);
    check(ljstudio_set_domain(a.get(),1)&&ljstudio_select_domain(a.get(),1));
    check(ljstudio_set_preamp(a.get(),-9)&&ljstudio_select_domain(a.get(),0));
    for(uint32_t family=0;family<2;++family)for(uint32_t i=0;i<ljstudio_preset_count(family);++i){
        check(ljstudio_preset(a.get(),family,i)&&ljstudio_count(a.get())==16);
        check(ljstudio_dynamic_get(a.get(),7,&read)&&read.enabled==1&&read.range==-12);
        check(ljstudio_domain(a.get())==1&&ljstudio_active(a.get())==0);
        check(ljstudio_select_domain(a.get(),1)&&ljstudio_preamp(a.get())==-9);
        check(ljstudio_select_domain(a.get(),0));
    }
    check(!ljstudio_preset(a.get(),0,13)&&!ljstudio_preset(a.get(),2,0));
    check(ljstudio_reset(b.get()));ljstudio_clear_history(b.get());
    uint32_t mode=0,width=0;int32_t balance=0;
    check(ljstudio_stereo_set(b.get(),4,20,120)&&ljstudio_stereo_get(b.get(),&mode,&balance,&width));
    check(mode==4&&balance==20&&width==120&&!ljstudio_stereo_set(b.get(),4,101,120));
    check(ljstudio_can_undo(b.get())&&ljstudio_undo(b.get())&&ljstudio_stereo_get(b.get(),&mode,&balance,&width)&&mode==0&&balance==0&&width==100);
    check(ljstudio_redo(b.get())&&ljstudio_stereo_get(b.get(),&mode,&balance,&width)&&mode==4&&width==120);
    check(ljstudio_set_bypass(b.get(),1)&&ljstudio_preset(b.get(),0,2)&&ljstudio_bypass(b.get())==1);
    check(ljstudio_set_bypass(b.get(),0)&&ljstudio_headroom(b.get())&&ljstudio_preamp(b.get())<=-1);
    check(ljstudio_set_domain(b.get(),1)&&!ljstudio_stereo_set(b.get(),0,0,100));
    check(ljstudio_set_preamp(b.get(),-3)&&ljstudio_select_domain(b.get(),1)&&ljstudio_set_preamp(b.get(),-9));
    check(ljstudio_set_domain(b.get(),2)&&ljstudio_preamp(b.get())==-3);
    check(ljstudio_select_domain(b.get(),1)&&ljstudio_preamp(b.get())==-9);
    ljstudio_clear_history(b.get());
    LJBand moving{};check(ljstudio_get(b.get(),3,&moving));const auto original=moving.gain;
    moving.gain=-7;check(ljstudio_set_grouped(b.get(),3,moving,1));
    moving.gain=-8;check(ljstudio_set_grouped(b.get(),3,moving,0));
    check(ljstudio_undo(b.get())&&ljstudio_get(b.get(),3,&moving)&&moving.gain==original&&!ljstudio_can_undo(b.get()));
    check(ljstudio_redo(b.get())&&ljstudio_get(b.get(),3,&moving)&&moving.gain==-8);
    std::unique_ptr<LJHiFiWorkspace,decltype(&ljhifi_destroy)> hifi(ljhifi_create(),ljhifi_destroy);
    check(hifi&&ljhifi_select_mode(hifi.get(),5)&&ljhifi_select_role(hifi.get(),5));
    auto token=ljhifi_epoch(hifi.get());
    check(ljhifi_edit(hifi.get(),token,0,-5)&&ljhifi_edit(hifi.get(),token,1,100)&&ljhifi_edit(hifi.get(),token,2,2));
    check(ljhifi_edit(hifi.get(),token,5,-4)&&ljhifi_edit(hifi.get(),token,6,1));
    check(ljhifi_get(hifi.get(),0,&got)&&got.gain==-5&&got.hz==100&&got.q==2);
    check(ljhifi_select_role(hifi.get(),0)&&ljhifi_preamp(hifi.get())==0&&!ljhifi_bypass(hifi.get()));
    check(ljhifi_select_role(hifi.get(),5)&&!ljhifi_edit(hifi.get(),token,0,3));
    check(ljhifi_preamp(hifi.get())==-4&&ljhifi_bypass(hifi.get()));
    check(ljstudio_reset(b.get()));ljstudio_clear_history(b.get());
    check(!ljstudio_has_reference(b.get())&&!ljstudio_compare_reference(b.get()));
    check(ljstudio_set_preamp(b.get(),-3)&&ljstudio_store_reference(b.get())&&ljstudio_has_reference(b.get()));
    check(ljstudio_set_preamp(b.get(),-9)&&ljstudio_compare_reference(b.get())&&ljstudio_preamp(b.get())==-3);
    check(ljstudio_compare_reference(b.get())&&ljstudio_preamp(b.get())==-9);
    check(ljstudio_undo(b.get())&&ljstudio_preamp(b.get())==-3);
    check(ljstudio_set_domain(b.get(),1)&&ljstudio_select_domain(b.get(),1)&&ljstudio_set_preamp(b.get(),-12));
    check(ljstudio_dynamic_set(b.get(),7,dynamic)&&ljstudio_store_reference(b.get()));
    check(ljstudio_reset(b.get())&&ljstudio_compare_reference(b.get()));
    check(ljstudio_domain(b.get())==1&&ljstudio_active(b.get())==1&&ljstudio_preamp(b.get())==-12);
    check(ljstudio_dynamic_get(b.get(),7,&read)&&read.enabled==1&&read.range==-12);
    std::array<double,601> phase{}, magnitude{};
    check(ljstudio_curve_phase(b.get(),magnitude.data(),phase.data(),phase.size()));
    check(ljstudio_curve(b.get(),curve.data(),curve.size()));
    for(size_t i=0;i<phase.size();++i)check(std::isfinite(phase[i])&&std::abs(phase[i])<=180&&std::abs(magnitude[i]-curve[i])<1e-9);
    check(!ljstudio_curve_phase(b.get(),magnitude.data(),phase.data(),1));
    check(!ljstudio_curve_phase(b.get(),magnitude.data(),magnitude.data(),magnitude.size()));
    check(ljstudio_reset(b.get())&&ljstudio_curve_phase(b.get(),magnitude.data(),phase.data(),phase.size()));
    for(double angle:phase)check(std::abs(angle)<1e-8);
    check(ljstudio_reset(b.get())&&ljstudio_vocal_preset(b.get(),0,7));
    check(ljstudio_domain(b.get())==2&&ljstudio_active(b.get())==1&&ljstudio_preamp(b.get())==0);
    check(ljstudio_select_domain(b.get(),0)&&ljstudio_preamp(b.get())==-24);
    check(ljstudio_vocal_preset(b.get(),1,7)&&ljstudio_active(b.get())==0&&ljstudio_preamp(b.get())==0);
    check(ljstudio_select_domain(b.get(),1)&&ljstudio_preamp(b.get())==-24);
    check(!ljstudio_vocal_preset(b.get(),4,7)&&!ljstudio_vocal_preset(b.get(),0,16));
    check(ljstudio_undo(b.get())&&ljstudio_domain(b.get())==2);
    // Natural vocal reduction/focus are supported modes 2 and 3.
    // Verify their active domain, selective cut, preserved headroom and
    // undo, rather than rejecting a now-valid mode.
    for(uint32_t mode:{2u,3u}){
        check(ljstudio_reset(b.get())&&ljstudio_set_preamp(b.get(),-3));
        check(ljstudio_vocal_preset(b.get(),mode,7));
        check(ljstudio_domain(b.get())==2&&ljstudio_active(b.get())==(mode==2?1u:0u));
        check(ljstudio_preamp(b.get())==-3);
        for(uint32_t i=0;i<16;++i){check(ljstudio_get(b.get(),i,&got)&&got.gain==0);}
        check(ljstudio_select_domain(b.get(),mode==2?0u:1u)&&ljstudio_preamp(b.get())==-3);
        unsigned cuts=0;
        for(uint32_t i=0;i<16;++i){
            check(ljstudio_get(b.get(),i,&got)&&got.gain<=0);
            if(got.gain<0)++cuts;
        }
        check(cuts==1);
        check(ljstudio_undo(b.get())&&ljstudio_domain(b.get())==0&&ljstudio_preamp(b.get())==-3);
    }
    check(ljstudio_reset(b.get()));
    LJBand high{};check(ljstudio_get(b.get(),15,&high));
    high.hz=16000;high.gain=-12;check(ljstudio_set(b.get(),15,high));
    const auto saved=ljstudio_export(b.get(),bytes.data(),bytes.size());check(saved);
    std::array<double,601> rate48{},rate192{};
    check(ljstudio_curve_at_rate(b.get(),48000,rate48.data(),nullptr,rate48.size()));
    check(ljstudio_curve(b.get(),curve.data(),curve.size()));
    for(size_t i=0;i<curve.size();++i)check(std::abs(curve[i]-rate48[i])<1e-9);
    for(uint32_t rate:{44100u,48000u,88200u,96000u,176400u,192000u}){
        check(ljstudio_curve_at_rate(b.get(),rate,rate192.data(),phase.data(),rate192.size()));
        for(size_t i=0;i<rate192.size();++i)check(std::isfinite(rate192[i])&&std::isfinite(phase[i]));
    }
    check(std::abs(rate48.back()-rate192.back())>.1);
    check(!ljstudio_curve_at_rate(b.get(),384000,rate192.data(),nullptr,rate192.size()));
    check(ljstudio_export(b.get(),again.data(),again.size())==saved&&std::equal(bytes.begin(),bytes.begin()+saved,again.begin()));
    std::cout<<"OK: editor validation, A/B, phase, vocal focus and actual-rate response\n";
}
