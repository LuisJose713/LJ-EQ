#include "display_spectrum.hpp"
#include <stdexcept>
#include <iostream>
using namespace ljeq;
using namespace ljeq::macos;
void check(bool ok){if(!ok)throw std::runtime_error("display spectrum");}
int main(){
    for(unsigned rate:{44100u,48000u,96000u,192000u}){
        Spectrum::Frame f{};f.size=8192;f.bins=4097;f.rate=rate;
        DisplaySpectrum d{};
        check(display_spectrum(f,d));
        for(float x:d.left)check(x==floor_db);
        const unsigned bin=unsigned(std::round(1000.*f.size/rate));
        f.left[bin]=.5f;f.right[bin]=.25f;
        check(display_spectrum(f,d));
        const auto at=std::max_element(d.left.begin(),d.left.end())-d.left.begin();
        check(at>=53&&at<=55);
        check(std::abs(d.left[at]+6.0206f)<.001f&&std::abs(d.right[at]+12.0412f)<.001f);
        f.left[bin]=NAN;f.right[bin]=INFINITY;
        check(display_spectrum(f,d)&&d.left[at]==floor_db&&d.right[at]==floor_db);
        f.bins=0;check(!display_spectrum(f,d));
    }
    std::cout<<"OK: logarithmic display, stereo isolation, peak dBFS, silence and invalid bins\n";
}
