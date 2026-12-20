#include <ljeq/calibration_import.hpp>
#include <iostream>
#include <stdexcept>
#include <string>
using namespace ljeq;
int main(){
    unsigned checks=0;
    auto check=[&](bool ok){++checks;if(!ok)throw std::runtime_error("calibration regression");};
    CalibrationDraft d{};
    const std::string good="\xef\xbb\xbf# example\r\nPreamp: -6.2 dB\r\nFilter 1: ON PK Fc 105 Hz Gain -2.4 dB Q 0.70\r\nFilter 3: OFF PK Fc 1000 Hz Gain +3 dB Q 2\n";
    check(parse_calibration(good,d).error==CalibrationError::ok);
    check(d.count==2&&d.has_preamp&&d.preamp_db==-6.2);
    check(d.bands[0].hz==105&&d.bands[0].gain_db==-2.4&&d.bands[0].q==.70&&d.bands[0].enabled);
    check(!d.bands[1].enabled&&d.bands[1].gain_db==3);
    for(const auto& invalid:{std::string(""),std::string("Preamp: -2 dB"),good+"Filter 1: ON PK Fc 100 Hz Gain 0 dB Q 1",good+"Preamp: -2 dB",good+"Include: other.txt",good+"Channel: L",good+"Filter 4: ON LSC Fc 100 Hz Gain 2 dB Q .7",good+"Filter 4: ON PK Fc 10 Hz Gain 0 dB Q 1",good+"Filter 4: ON PK Fc 100 Hz Gain 25 dB Q 1",good+"Filter 4: ON PK Fc 100 Hz Gain 0 dB Q 11",good+"Filter 4: ON PK Fc nan Hz Gain 0 dB Q 1",good+"Filter 4: ON PK Fc 100 Hz Gain 0 dB Q 1 extra",good+"Filter 32: ON PK Fc 100 Hz Gain 0 dB Q 1",std::string(16385,'x')}){
        check(parse_calibration(invalid,d).error!=CalibrationError::ok);
        check(d.count==2&&d.preamp_db==-6.2&&d.bands[0].hz==105&&!d.bands[1].enabled);
    }
    std::string full;
    for(unsigned i=1;i<=LJEQ_MAX_BANDS;++i)full+="Filter "+std::to_string(i)+": ON PK Fc 1000 Hz Gain 0 dB Q 1\n";
    check(parse_calibration(full,d).error==CalibrationError::ok&&d.count==LJEQ_MAX_BANDS&&!d.has_preamp);
    check(parse_calibration("Filter 1: ON PK Fc 20 Hz Gain -24 dB Q .25\nFilter 2: ON PK Fc 20000 Hz Gain 24 dB Q 10",d).error==CalibrationError::ok&&d.count==2);
    std::cout<<"OK: "<<checks<<" calibration import checks\n";
}
