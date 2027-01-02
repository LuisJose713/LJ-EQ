#include <ljeq/studio_analysis.hpp>
#include <ljeq/spectrum.hpp>
#include <iostream>
#include <stdexcept>
#include <vector>

int main(){
    using namespace ljeq::analysis;
    auto check=[](bool ok,const char* description){if(!ok)throw std::runtime_error(description);};
    uint64_t next_idle=0;
    unsigned paints=0;
    for(uint64_t now=0;now<5000;now+=50)
        paints+=monitor_repaint_due(now,next_idle,false,false);
    check(paints==10,"idle monitor redraws twice per second instead of twenty");
    check(monitor_repaint_due(4950,next_idle,false,true),"endpoint/status change bypasses idle throttle");
    check(monitor_repaint_due(5000,next_idle,true,false),"active analysis never throttled");
    check(monitor_repaint_due(5050,next_idle,true,false),"active analysis retains full cadence");
    check(monitor_repaint_due(5100,next_idle,false,true),"signal loss redraws immediately");
    check(!monitor_repaint_due(5150,next_idle,false,false),"steady idle remains throttled");
    check(!channel_maximum(.5,NAN,true).valid&&!channel_maximum(-1,1,true).valid,"invalid stereo measurements");
    check(!channel_maximum(1,1,false).valid&&channel_maximum(0,0,true).db==-INFINITY,"absent vs silent");
    check(channel_maximum(.25,1,true).overload,"detect right-channel overload");
    ljeq_loudness_v1 loud{};
    constexpr unsigned local=LJEQ_LOUD_M_READY|LJEQ_LOUD_S_READY;
    constexpr unsigned history=LJEQ_LOUD_I_READY|LJEQ_LOUD_R_READY|LJEQ_LOUD_R_60S;
    loud.flags=local|history;
    check(usable_loudness(loud)==loud.flags,"complete history");
    for(auto flag:{LJEQ_LOUD_LOSS,LJEQ_LOUD_OVERFLOW}){
        loud.flags=local|history|flag;
        check(usable_loudness(loud)==(local|flag),"discard incomplete I and LRA, preserve local readings");
    }
    loud.flags=local|history;loud.gaps=1;
    check(usable_loudness(loud)==local,"gap invalidates history");
    loud.gaps=0;loud.dropped_frames=1;
    check(usable_loudness(loud)==local,"dropped audio invalidates history");

    ljeq_spectrum_v1 f{};
    check(!valid(f)&&!frozen_peak(f).hz,"empty FFT");
    ljeq_settings_v1 bands{};
    bands.count=3;
    bands.bands[0].enabled=bands.bands[1].enabled=1;
    bands.bands[0].hz=500;bands.bands[1].hz=1750;bands.bands[2].hz=1000;
    check(FrozenPeak{1000,-6}.nearest(bands)==1,"log distance and disabled filter");
    check(FrozenPeak{1000,-6}.nearest({})==LJEQ_MAX_BANDS,"no eligible band");
    bands.bands[1].hz=2000;
    check(FrozenPeak{1000,-6}.nearest(bands)==0,"stable ties");
    bands.count=LJEQ_MAX_BANDS+1;
    check(FrozenPeak{1000,-6}.nearest(bands)==LJEQ_MAX_BANDS,"invalid band count");
    for(unsigned rate:{44100u,48000u,96000u,192000u})for(unsigned n:{1024u,2048u,4096u,8192u}){
        f.rate=rate;f.fft_size=n;f.bins=n/2+1;f.end_frame=n;
        check(!frozen_peak(f).hz,"silence has no peak");
        const unsigned k=unsigned(std::round(1000.*n/rate));
        f.left[0]=1;f.right[n/2]=1;f.left[k]=.25f;f.right[k]=.5f;
        const auto peak=frozen_peak(f);
        check(peak.hz==double(k)*rate/n&&std::abs(peak.db+6.0206)<.001,"stronger channel, ignore DC and Nyquist");
        f.gaps=1;check(!frozen_peak(f).hz,"reject gaps");f.gaps=0;
        f.dropped_frames=1;check(!frozen_peak(f).hz,"reject losses");f.dropped_frames=0;
        f.left[k]=NAN;check(!frozen_peak(f).hz,"invalid channel");
        f.left[k]=f.right[k]=f.left[0]=f.right[n/2]=0;
        unsigned count=0;
        double last=0;
        project(f,301,[&](unsigned k,double hz,double mag){
            check(k==count&&hz>last&&mag==0,"ordered frequencies and silent spectrum");
            ++count;last=hz;
        });
        check(count==301&&std::abs(last-20000)<1e-6,"full graph coverage");
    }
    f.fft_size=8192;f.rate=48000;f.bins=4097;f.end_frame=8192;
    f.left[0]=1;f.right[2943]=.75f;f.left[100]=NAN;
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
    highest=0;
    project(f,301,[&](unsigned,double,double mag){highest=std::max(mag,highest);});
    check(std::abs(highest-.5)<1e-5,"strongest channel retained in EQ overlay");
    check(std::abs(f.left[4]-.25)<1e-5&&std::abs(f.right[679]-.5)<1e-5,"linear peak scale");
    // The trace follows the strongest channel at each plotted frequency,
    // independently of the display period and the number of repaints.
    for(unsigned rate:{44100u,48000u,96000u,192000u}){
        for(unsigned period:{50u,100u,200u}){
            SpectrumPeaks peaks;
            f={};f.rate=rate;f.fft_size=2048;f.bins=1025;f.end_frame=2048;
            f.left[120]=1.f;
            peaks.observe(f);
            unsigned ix=0;
            for(unsigned i=0;i<plot_points;++i)if(peaks.live(i)>peaks.live(ix))ix=i;
            check(peaks.ready()&&peaks.level(ix)==1.,"peak attack");
            f.left[120]=0;
            f.right[185]=.5f;
            for(unsigned ms=period;ms<=2500;ms+=period){
                f.end_frame=2048+uint64_t(ms)*rate/1000;
                peaks.observe(f);
                const double expected=1.-.12*std::max(0.,ms/1000.-1.5);
                check(peaks.live(ix)==0&&std::abs(peaks.level(ix)-expected)<1.e-9,"audio-clock decay");
                peaks.observe(f);
                check(std::abs(peaks.level(ix)-expected)<1.e-9,"repainting cannot age peaks");
            }
            double right_peak=0;
            for(unsigned i=0;i<plot_points;++i)right_peak=std::max(right_peak,peaks.live(i));
            check(std::abs(right_peak-plot_level(.5))<1e-9,"independent right-hand peak");
            f.gaps++;peaks.observe(f);
            check(peaks.level(ix)==0,"gap clears old trace");
            f.left[120]=1;f.end_frame+=2048;peaks.observe(f);
            f.left[120]=0;f.dropped_frames++;peaks.observe(f);
            check(peaks.level(ix)==0,"dropped audio clears old trace");
            f.left[120]=1;f.end_frame+=2048;peaks.observe(f);
            f.left[120]=0;f.end_frame=2048;peaks.observe(f);
            check(peaks.level(ix)==0,"restarted stream clears old trace");
            f.left[120]=1;f.end_frame+=2048;peaks.observe(f);
            f.left[120]=0;f.rate=rate==48000?44100:48000;peaks.observe(f);
            check(peaks.level(ix)==0,"sample rate change");
            peaks.clear();check(!peaks.ready()&&peaks.live(ix)==0,"clear on endpoint change");
            f.bins=0;peaks.observe(f);check(!peaks.ready(),"ignore malformed FFT");
        }
    }
    std::cout<<"PASS: signal validity, loudness history and EQ spectrum projection\n";
}
