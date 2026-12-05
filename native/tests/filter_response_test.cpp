#include <ljeq/direct_effect.hpp>
#include <algorithm>
#include <array>
#include <cmath>
#include <complex>
#include <iostream>
#include <numbers>
#include <stdexcept>

namespace {
// These three gains follow from the definition of each EQ shape. They are
// independent of the coefficients and response-plot code used by Studio.
constexpr double tolerance_db=.01;
bool measure(unsigned rate,unsigned kind,unsigned centre_hz,double gain_db,double& worst){
    ljeq_settings_v1 settings{};
    if(ljeq_defaults(&settings,sizeof(settings))!=LJEQ_OK)throw std::runtime_error("defaults");
    settings.count=LJEQ_MAX_BANDS;
    settings.preamp_db=-6;
    settings.bands[LJEQ_MAX_BANDS-1]={double(centre_hz),gain_db,centre_hz==20?2.:10.,
                                      gain_db<0?.1:1.,kind,1};
    constexpr unsigned block_frames=127;
    ljeq::DirectEffect effect;
    if(effect.lock(rate,2,block_frames,settings)!=LJEQ_OK)throw std::runtime_error("format lock");

    // Read the left-channel impulse response. Leave enough time for the
    // narrow bass filter to decay, then estimate H(0), H(fc) and H(Nyquist).
    constexpr float impulse=1.f/64;
    std::array<float,2*block_frames> pcm{};
    pcm[0]=impulse;
    const unsigned length=centre_hz==20?2*rate:rate/8;
    const auto rotation=std::polar(1.,-2*std::numbers::pi*centre_hz/rate);
    std::complex<double> phase=1.,centre{};
    double dc=0,nyquist=0;
    for(unsigned first=0;first<length;){
        const auto count=std::min(block_frames,length-first);
        if(effect.process(pcm,pcm,count,first!=0).status!=LJEQ_OK)throw std::runtime_error("impulse processing");
        for(unsigned i=0;i<count;++i){
            const double value=pcm[2*i]/double(impulse);
            if(pcm[2*i+1]!=0.f)throw std::runtime_error("impulse leaked into the right channel");
            dc+=value;
            nyquist+=((first+i)%2)?-value:value;
            centre+=phase*value;
            phase*=rotation;
        }
        first+=count;
    }
    const std::array<double,3> magnitude{std::abs(dc),std::abs(centre),std::abs(nyquist)};
    const std::array<double,3> band_gain{kind==LJEQ_LOW?gain_db:0.,kind==LJEQ_BELL?gain_db:gain_db/2.,
                                        kind==LJEQ_HIGH?gain_db:0.};
    for(unsigned i=0;i<magnitude.size();++i){
        const double measured=20*std::log10(magnitude[i]);
        const double expected=settings.preamp_db+band_gain[i];
        const double error=std::abs(measured-expected);
        if(!std::isfinite(error)||error>tolerance_db){
            std::cerr<<rate<<" Hz, filter "<<kind<<" at "<<centre_hz<<" Hz, "<<gain_db
                     <<" dB, probe "<<i<<": expected "<<expected<<" dB, measured "<<measured<<" dB\n";
            return false;
        }
        worst=std::max(worst,error);
    }
    return true;
}
}

int main(){
    double worst=0;
    unsigned cases=0;
    for(const unsigned rate:{44100u,48000u,88200u,96000u,176400u,192000u})
        for(const unsigned kind:{LJEQ_LOW,LJEQ_BELL,LJEQ_HIGH})
            for(const unsigned centre_hz:{20u,1000u,20000u})
                for(const double gain:{-24.,24.}){
                    if(!measure(rate,kind,centre_hz,gain,worst))return 1;
                    ++cases;
                }
    std::cout<<"OK: "<<3*cases<<" independent PCM gain measurements across "<<cases
             <<" filter configurations, maximum error "<<worst<<" dB\n";
}
