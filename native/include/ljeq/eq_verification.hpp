#pragma once
#include <ljeq/advanced_profile.hpp>
#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <span>

namespace ljeq {
// Does the sound that leaves Windows carry the curve shown on screen?
// Compare the spectrum before the system effects with the one after them.
// Volumes differ between both taps, so only the shape of the difference is
// used, never its overall level. A flat curve cannot be checked this way.
enum class EqEvidence { waiting, verified, no_effect, flat_curve, unclear };

struct EqMetrics {
    unsigned observations=0,bands=0;
    double rms_error_db=0;
};

class EqCheck {
public:
    static constexpr unsigned bands=16;
    static constexpr double low_hz=50,high_hz=16000;
    // Blocks of signal needed before any verdict (about two seconds).
    static constexpr unsigned required=40;
private:
    std::array<double,bands> before{},after{};
    unsigned observations=0;
    static double edge(unsigned i) noexcept {
        static const auto hz=[]{
            std::array<double,bands+1> result{};
            for(unsigned b=0;b<=bands;++b)result[b]=low_hz*std::pow(high_hz/low_hz,double(b)/bands);
            return result;
        }();
        return hz[i];
    }
    static bool usable(const ljeq_spectrum_v1& s) noexcept {
        return s.rate>=44100&&s.rate<=192000&&s.fft_size>=1024&&s.bins==s.fft_size/2+1&&s.bins<=LJEQ_SPECTRUM_MAX_BINS;
    }
    // Mean power per bin of each band, both channels together.
    static bool measure(const ljeq_spectrum_v1& s,std::array<double,bands>& out) noexcept {
        const double step=double(s.rate)/s.fft_size;
        for(unsigned b=0;b<bands;++b){
            const auto first=static_cast<unsigned>(std::ceil(edge(b)/step));
            const auto last=static_cast<unsigned>(std::ceil(edge(b+1)/step));
            // At high sample rates a low band can lie between two FFT bins.
            // Do not borrow the first bin of the next band and count it twice.
            if(first==last){out[b]=0.;continue;}
            double sum=0;
            for(unsigned k=first;k<last;++k){
                const double l=s.left[k],r=s.right[k];
                if(!std::isfinite(l)||!std::isfinite(r))return false;
                sum+=l*l+r*r;
            }
            out[b]=sum/(2.*(last-first));
        }
        return true;
    }
public:
    void reset() noexcept {before={};after={};observations=0;}
    unsigned count() const noexcept {return observations;}
    // One pair of spectra taken at about the same time. Silence is ignored.
    bool add(const ljeq_spectrum_v1& input,const ljeq_spectrum_v1& output) noexcept {
        if(!usable(input)||!usable(output)||input.rate!=output.rate||input.fft_size!=output.fft_size)return false;
        std::array<double,bands> x{},y{};
        if(!measure(input,x)||!measure(output,y))return false;
        double loud=0;
        for(double v:x)loud=std::max(loud,v);
        if(loud<1.e-7||*std::max_element(y.begin(),y.end())<1.e-12)return false;
        // A plain average at first, then forget old blocks slowly.
        const double weight=std::max(.03,1./(observations+1));
        for(unsigned b=0;b<bands;++b){
            before[b]+=weight*(x[b]-before[b]);
            after[b]+=weight*(y[b]-after[b]);
        }
        if(observations<1000000)++observations;
        return true;
    }
    // curve: EQ response in dB, uniformly spaced on a log axis from 20 Hz to 20 kHz.
    EqEvidence verdict(std::span<const double> curve,EqMetrics* details=nullptr) const noexcept {
        if(details)*details={observations};
        if(curve.size()<bands*2)return EqEvidence::waiting;
        constexpr double floor_db=-30;
        std::array<double,bands> expected{},measured{};
        double loud=0;
        for(double v:before)loud=std::max(loud,v);
        unsigned used=0;
        for(unsigned b=0;b<bands;++b){
            if(observations&&!(before[b]>loud*3.e-4))continue; // Not enough signal in this band.
            const auto at=[&](double hz){
                return std::clamp(std::log10(hz/20.)/3.,0.,1.)*double(curve.size()-1);
            };
            const auto first=static_cast<std::size_t>(at(edge(b)));
            const auto last=std::min(curve.size()-1,static_cast<std::size_t>(at(edge(b+1))));
            double power=0;
            for(auto i=first;i<=last;++i){
                if(!std::isfinite(curve[i]))return EqEvidence::waiting;
                power+=std::pow(10.,std::clamp(curve[i],-60.,60.)/10.);
            }
            expected[used]=std::max(floor_db,10.*std::log10(power/double(last-first+1)));
            measured[used]=observations?std::max(floor_db,10.*std::log10(std::max(after[b],1.e-20)/before[b])):0;
            ++used;
        }
        if(details)details->bands=used;
        if(used<8)return observations<required?EqEvidence::waiting:EqEvidence::unclear;
        double mean_e=0,mean_m=0;
        for(unsigned i=0;i<used;++i){mean_e+=expected[i];mean_m+=measured[i];}
        mean_e/=used;mean_m/=used;
        double spread=0,with=0,without=0;
        for(unsigned i=0;i<used;++i){
            const double e=expected[i]-mean_e,m=measured[i]-mean_m;
            spread+=e*e;with+=(m-e)*(m-e);without+=m*m;
        }
        spread=std::sqrt(spread/used);with=std::sqrt(with/used);without=std::sqrt(without/used);
        if(details)details->rms_error_db=with;
        // Under 1.5 dB of shape the two hypotheses cannot be told apart.
        if(spread<1.5)return EqEvidence::flat_curve;
        if(observations<required)return EqEvidence::waiting;
        const double limit=std::max(1.,.45*spread);
        if(with<=limit&&with<.6*without)return EqEvidence::verified;
        if(without<=limit&&without<.6*with)return EqEvidence::no_effect;
        return EqEvidence::unclear;
    }
};

// A verdict belongs to a continuous sequence of comparable measurements.
// The editor also resets this window on each output or profile submission.
class LiveEqCheck {
    EqCheck samples;
    EqEvidence result=EqEvidence::waiting;
    EqMetrics metrics{};
    std::uint64_t ready_at=0,last_pair=0,input_end=0,output_end=0;
    unsigned rate=0;
    bool post_mix=false;
public:
    static bool comparable(const AdvancedProfile& p) noexcept {
        return !p.domain&&!p.first.bypass&&!p.dynamic_enabled()&&AdvancedProfileCodec::neutral(p.first);
    }
    EqEvidence evidence() const noexcept {return result;}
    EqMetrics details() const noexcept {return metrics;}
    void reset() noexcept {
        samples.reset();result=EqEvidence::waiting;metrics={};
        ready_at=last_pair=input_end=output_end=0;rate=0;
    }
    void update(std::uint64_t now,unsigned hz,bool post,const ljeq_spectrum_v1& in,
                const ljeq_spectrum_v1& out,std::span<const double> curve) noexcept {
        if(!hz||in.rate!=hz||out.rate!=hz){reset();return;}
        if(rate!=hz||post_mix!=post||in.end_frame<input_end||out.end_frame<output_end||
           (last_pair&&now>last_pair+350)){
            reset();rate=hz;post_mix=post;
            ready_at=now+900; // Allow the new profile and both FFTs to settle.
        }
        if(now<ready_at){input_end=in.end_frame;output_end=out.end_frame;return;}
        if(in.end_frame==input_end||out.end_frame==output_end)return;
        input_end=in.end_frame;output_end=out.end_frame;
        if(!samples.add(in,out))return;
        last_pair=now;
        // Keep every measurement but evaluate the logarithmic response at most
        // once per four new spectra, including the first complete window.
        metrics.observations=samples.count();
        if(samples.count()!=1&&samples.count()%4!=0)return;
        result=samples.verdict(curve,&metrics);
        // A pre-mix tap may already contain the effect.
        if(result==EqEvidence::no_effect&&!post_mix)result=EqEvidence::unclear;
    }
};
}
