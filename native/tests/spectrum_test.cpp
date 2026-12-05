#include <ljeq/spectrum.hpp>
#include <iostream>
#include <stdexcept>
#include <vector>
#include <memory>
#include <limits>
using namespace ljeq;
void check(bool ok){if(!ok)throw std::runtime_error("spectrum regression");}
int main(){
    auto fft=std::make_unique<Spectrum>();auto out=std::make_unique<Spectrum::Frame>();unsigned cases=0;
    for(unsigned rate:{44100u,48000u,96000u,192000u})for(unsigned n:{1024u,2048u,4096u,8192u}){
        check(fft->configure(rate,n));std::vector<float> pcm(n*2);unsigned l=17,r=n/8;
        for(unsigned i=0;i<n;++i){pcm[2*i]=.5f*std::sin(2*std::numbers::pi*l*i/n);pcm[2*i+1]=.25f*std::cos(2*std::numbers::pi*r*i/n);}
        auto original=pcm;check(fft->analyze(pcm,2,*out)&&pcm==original&&out->bins==n/2+1&&out->rate==rate&&out->size==n);
        check(std::abs(out->left[l]-.5)<1e-7&&std::abs(out->right[r]-.25)<1e-7&&out->left[r]<1e-7&&out->right[l]<1e-7);
        check(std::abs(out->left[l-1]-.25)<1e-7&&std::abs(out->left[l+1]-.25)<1e-7);
        check(std::max_element(out->left.begin(),out->left.end())==out->left.begin()+l);
        check(std::max_element(out->right.begin(),out->right.end())==out->right.begin()+r);
        for(unsigned i=0;i<n;++i){pcm[2*i]=.3f;pcm[2*i+1]=i%2?-.4f:.4f;}
        check(fft->analyze(pcm,2,*out)&&std::abs(out->left[0]-.3)<1e-7&&std::abs(out->right[n/2]-.4)<1e-7);
        std::vector<float> mono(n,0);mono[0]=std::numeric_limits<float>::quiet_NaN();check(fft->analyze(mono,1,*out)&&out->left==out->right&&std::all_of(out->left.begin(),out->left.end(),[](float v){return v==0;}));
        check(!fft->configure(rate,3000)&&!fft->analyze(mono,2,*out)&&out->size==n);
        // Independent direct DFT on arbitrary non-bin-centred input.
        for(unsigned i=0;i<n;++i)mono[i]=.2f*std::sin(.019*i)+.13f*std::cos(.137*i);
        check(fft->analyze(mono,1,*out));for(unsigned k:{0u,3u,17u,n/4,n/2}){std::complex<double> ref{};for(unsigned i=0;i<n;++i)ref+=double(mono[i])*(.5-.5*std::cos(2*std::numbers::pi*i/n))*std::polar(1.,-2*std::numbers::pi*k*i/n);double amplitude=std::abs(ref)*(k==0||k==n/2?2.:4.)/n;check(std::abs(out->left[k]-amplitude)<1e-7);}
        ++cases;
    }
    std::cout<<"OK: "<<cases<<" FFT size/rate configurations, exact-bin amplitude, DC/Nyquist, Hann response, stereo isolation, direct DFT agreement and bounds\n";
}
