#include <ljeq/studio_analysis.hpp>
#include <ljeq/spectrum.hpp>
#include <iostream>
#include <stdexcept>
#include <vector>

int main(){
    using namespace ljeq::analysis;
    auto check=[](bool ok,const char* description){if(!ok)throw std::runtime_error(description);};
    Levels v;
    const auto& l=v.channel[0];const auto& r=v.channel[1];
    ljeq_meter_v1 m{};
    v.observe(m,true,0);check(!l.valid,"requires audio frames");
    m.frames=64;m.peak_l=1;m.peak_r=.5;
    v.observe(m,true,100);
    check(l.valid&&l.held==0&&std::abs(r.held+6.0206)<.001,"independent L/R");
    m.peak_l=.1f;m.rms_l=.1f;m.peak_r=1;
    v.observe(m,true,150);check(l.peak==0&&r.peak<0,"duplicate frame ignored");
    ++m.frames;v.observe(m,true,400);
    check(std::abs(l.smooth-.09)<1e-6&&r.held==0,"RMS response and rising right peak");
    ++m.frames;v.observe(m,true,2100);check(l.held==0,"two second boundary");
    ++m.frames;v.observe(m,true,2600);check(l.held==-9,"18 dB per second release");
    v.reset_peaks();check(l.held==l.peak&&r.held==0,"reset to current reading");
    m.peak_l=NAN;++m.frames;v.observe(m,true,2800);check(!l.valid&&r.valid,"invalid channel isolated");
    m={};m.frames=1;v.observe(m,true,3000);
    check(r.valid&&r.held==-INFINITY&&l.smooth==0,"new stream starts in silence");
    v.observe(m,false,3050);check(!l.valid&&!r.valid,"disconnected");

    ljeq_spectrum_v1 f{};
    check(!valid(f)&&Axis(f,bands[0]).nearest(.5)==0,"empty FFT");
    for(unsigned rate:{44100u,48000u,96000u,192000u})for(unsigned n:{1024u,2048u,4096u,8192u}){
        f.rate=rate;f.fft_size=n;f.bins=n/2+1;f.end_frame=n;
        for(auto range:bands){
            const Axis a(f,range);
            check(a.first>0&&a.last<f.bins&&a.first<=a.last,"valid visible bins");
            check(a.nearest(-1)==a.first&&a.nearest(2)==a.last,"probe clamps");
            for(auto k=a.first;k<=a.last;++k)check(a.nearest(a.fraction(k*a.step))==k,"probe roundtrip");
        }
    }
    f.fft_size=8192;f.rate=48000;f.bins=4097;f.end_frame=8192;
    f.left[0]=1;f.right[2943]=.75f;f.left[100]=NAN;
    check(Axis(f,bands[0]).strongest(f)==2943&&Axis(f,bands[1]).strongest(f)==0,"ignore DC, NaN and hidden peaks");
    double highest=0;unsigned count=0;
    project(f,301,[&](unsigned,double,double mag){highest=std::max(mag,highest);++count;});
    check(highest==.75&&count==301,"isolated high frequency bin survives downsampling");
    f.bins=4096;check(!valid(f),"mismatched frame");
    f.bins=4097;f.end_frame=10;check(!valid(f),"incomplete window");

    // Verify the display model against real Hann-windowed stereo FFT output.
    ljeq::Spectrum fft;ljeq::Spectrum::Frame out{};
    std::vector<float> pcm(4096);
    for(unsigned i=0;i<2048;++i){
        pcm[2*i]=.25f*float(std::sin(2*std::numbers::pi*4*i/2048));
        pcm[2*i+1]=.5f*float(std::sin(2*std::numbers::pi*679*i/2048));
    }
    check(fft.configure(48000,2048)&&fft.analyze(pcm,2,out),"real FFT");
    f={};f.fft_size=out.size;f.rate=out.rate;f.bins=out.bins;f.end_frame=out.size;
    std::copy_n(out.left.begin(),out.bins,f.left);std::copy_n(out.right.begin(),out.bins,f.right);
    check(Axis(f,bands[1]).strongest(f)==4&&Axis(f,bands[0]).strongest(f)==679,"stereo bin selection");
    const Axis full(f,bands[0]);
    check(full.strongest(f,1)==4&&full.strongest(f,2)==679,"isolate channel for spectrum inspection");
    check(std::abs(f.left[4]-.25)<1e-5&&std::abs(f.right[679]-.5)<1e-5,"linear peak scale");
    std::cout<<"PASS: stereo FFT, probe, projection and peak hold\n";
}
