#include "studio_bridge.h"
#include <array>
#include <cmath>
#include <stdexcept>
#include <iostream>
#include <memory>
void check(bool ok){if(!ok)throw std::runtime_error("macOS Studio bridge regression");}
int main(){
    std::unique_ptr<LJStudio,decltype(&ljstudio_destroy)> a(ljstudio_create(),ljstudio_destroy),b(ljstudio_create(),ljstudio_destroy);
    check(a&&b&&ljstudio_count(a.get())==16);
    LJBand band{};check(ljstudio_get(a.get(),7,&band));band.gain=-7.5;band.hz=1000;band.q=2;
    check(ljstudio_set(a.get(),7,band));auto invalid=band;invalid.q=-1;
    check(!ljstudio_set(a.get(),7,invalid));LJBand got{};check(ljstudio_get(a.get(),7,&got)&&got.q==2);
    check(ljstudio_set_preamp(a.get(),-3));std::array<double,601> curve{};check(ljstudio_curve(a.get(),curve.data(),curve.size()));
    for(double db:curve)check(std::isfinite(db));
    std::array<char,16384> bytes{},again{};auto n=ljstudio_export(a.get(),bytes.data(),bytes.size());
    check(n&&ljstudio_import(b.get(),bytes.data(),n));check(ljstudio_export(b.get(),again.data(),again.size())==n);
    check(std::equal(bytes.begin(),bytes.begin()+n,again.begin()));
    check(!ljstudio_import(b.get(),"invalid",7)&&ljstudio_preamp(b.get())==-3);
    check(ljstudio_reset(b.get())&&ljstudio_count(b.get())==16&&ljstudio_preamp(b.get())==0);
    std::cout<<"OK: editor validation, curve and transactional profile roundtrip\n";
}
