#include <ljeq/oversampled_peak.hpp>
#include <iostream>
#include <vector>
#include <stdexcept>
#include <limits>
using namespace ljeq;
void check(bool ok){if(!ok)throw std::runtime_error("oversampled peak regression");}
int main(){
    constexpr std::size_t n=4096;
    std::vector<float> pcm(n*2);
    // Fs/4, phase pi/4: discrete amplitude 0.848528, reconstructed 1.2.
    double sample=0;
    for(std::size_t i=0;i<n;++i){pcm[i*2]=1.2f*std::sin(std::numbers::pi*(double(i%4)/2.+.25));pcm[i*2+1]=pcm[i*2]*.25f;sample=std::max(sample,double(std::abs(pcm[i*2])));}
    OversampledPeak p;OversampledPeak::Peaks warm{},all{};
    check(p.measure(pcm,128,2,warm));check(p.measure(std::span(pcm).subspan(256),n-128,2,all));
    check(sample<1&&all.left>1&&std::abs(all.left-1.2)<.003&&std::abs(all.right-all.left/4)<1e-9);
    std::cout<<"sample "<<20*std::log10(sample)<<" dBFS, interpolated "<<20*std::log10(all.left)<<" dB, right "<<20*std::log10(all.right)<<" dB\n";
    OversampledPeak split;check(split.measure(pcm,128,2,warm));OversampledPeak::Peaks merged{};
    for(std::size_t i=128;i<n;){const auto count=std::min<std::size_t>(n-i,1+i%97);OversampledPeak::Peaks block;check(split.measure(std::span(pcm).subspan(i*2),count,2,block));merged.left=std::max(merged.left,block.left);merged.right=std::max(merged.right,block.right);i+=count;}
    check(merged.left==all.left&&merged.right==all.right);
    for(double frequency:{.01,.1,.25,.4}){
        p.reset();for(std::size_t i=0;i<n;++i){pcm[i*2]=.7f*std::sin(2*std::numbers::pi*frequency*i+.31);pcm[i*2+1]=0;}
        check(p.measure(pcm,128,2,warm));check(p.measure(std::span(pcm).subspan(256),n-128,2,all));
        check(std::abs(20*std::log10(all.left/.7))<.35&&all.right==0);
    }
    // Compare every stereo result against independent scalar FIRs, including
    // impulse tails, nonfinite samples, long silence and restart.
    p.reset();
    const auto kernel=interpolation_kernel();
    std::array<std::array<double,interpolation_taps>,2> history{};
    for(unsigned i=0;i<2048;++i){
        const bool silence=(i%256)>=150;
        float pair[]={silence?0.f:float(.86*std::sin(.43*i)),silence?0.f:float(.4*std::cos(.77*i))};
        if(i%101==1)pair[1]=std::numeric_limits<float>::infinity();
        check(p.measure(pair,1,2,all));
        for(unsigned ch=0;ch<2;++ch){
            auto& h=history[ch];
            std::copy_backward(h.begin(),h.end()-1,h.end());
            h[0]=std::isfinite(pair[ch])?pair[ch]:0;
            double maximum=std::abs(h[0]);
            for(const auto& weights:kernel){
                double sum=0;for(unsigned k=0;k<h.size();++k)sum+=h[k]*weights[k];
                maximum=std::max(maximum,std::abs(sum));
            }
            check(std::abs((ch?all.right:all.left)-maximum)<1e-12);
        }
    }
    p.reset();float mono[64];std::fill_n(mono,64,.5f);check(p.measure(mono,32,1,warm));check(p.measure(std::span(mono).subspan(32),32,1,all));check(std::abs(all.left-.5)<1e-9&&all.right==all.left);
    p.reset();std::fill_n(mono,64,0.f);mono[0]=std::numeric_limits<float>::quiet_NaN();check(p.measure(mono,64,1,all)&&all.left==0&&all.right==0);
    check(!p.measure(mono,65,1,all)&&!p.measure(mono,1,3,all));
    std::cout<<"OK: intersample overshoot, channel isolation, block invariance, four sine frequencies, DC, reset and malformed input\n";
}
