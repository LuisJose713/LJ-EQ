#pragma once
#include <ljeq/studio_session.hpp>
#include <ljeq/spectrum.hpp>
#include <ljeq/meter.hpp>

namespace ljeq {
// Owned by the process-loopback worker. IN is analysis only. Keep the newest
// stereo window and run at most one FFT per display tick, after ReleaseBuffer.
class InputAnalysis {
    static constexpr size_t frames=2048, samples=frames*2;
    Spectrum fft;
    Spectrum::Frame spectrum{};
    Meter meter;
    StudioSession::Reading latest{};
    std::array<float,samples*2> ring{};
    size_t head=0,filled=0;
public:
    bool start(unsigned rate) noexcept {return fft.configure(rate,frames);}
    void push(std::span<const float> stereo,bool analyze,bool gap=false) noexcept {
        if(stereo.empty()||stereo.size()%2)return;
        meter.publish(stereo.data(),stereo.size()/2,2,false);
        if(gap||!analyze){head=filled=0;latest.analysis.spectrum_status=LJEQ_BUSY;}
        if(!analyze)return;
        if(stereo.size()>samples)stereo=stereo.last(samples);
        while(!stereo.empty()){
            const auto n=std::min(samples-head,stereo.size());
            std::copy_n(stereo.data(),n,ring.data()+head);
            std::copy_n(stereo.data(),n,ring.data()+head+samples);
            head=(head+n)%samples;filled=std::min(samples,filled+n);
            stereo=stereo.subspan(n);
        }
    }
    const StudioSession::Reading& read() noexcept {
        Meter::Snapshot m{};
        if(!meter.snapshot(m)||!m.frames||m.frames==latest.meter.audio.audio.frames)return latest;
        latest.running=true;latest.meter_status=LJEQ_OK;
        latest.meter.audio.audio={m.peak_l,m.peak_r,m.rms_l,m.rms_r,m.correlation,0,m.frames,0};
        if(filled==samples&&fft.analyze(std::span(ring).subspan(head,samples),2,spectrum)){
            auto& out=latest.analysis.spectrum;
            out.fft_size=spectrum.size;out.rate=spectrum.rate;out.bins=spectrum.bins;
            out.end_frame=m.frames;
            std::copy_n(spectrum.left.data(),out.bins,out.left);
            std::copy_n(spectrum.right.data(),out.bins,out.right);
            latest.analysis.spectrum_status=LJEQ_OK;++latest.analysis.spectra;
        }
        return latest;
    }
};
}
