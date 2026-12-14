#pragma once
#include <cmath>
#include <cstddef>
#include <span>

namespace ljeq {
// Resumen de la curva estática del canal visible, con su preamplificador.
// No es una medición de la música ni sustituye al cálculo refinado de Auto Preamp.
struct CurveReadout {
    double peak_db=0, hz=0;
    bool valid=false, boost=false, limited=false;
};
inline CurveReadout curve_readout(std::span<const double> db,double preamp,bool bypass) noexcept {
    if(bypass||db.size()<2||db.size()>4096||!std::isfinite(preamp))return {};
    std::size_t highest=0;
    double low=db[0];
    for(std::size_t i=0;i<db.size();++i){
        if(!std::isfinite(db[i]))return {};
        if(db[i]>db[highest])highest=i;
        if(db[i]<low)low=db[i];
    }
    // No atribuir una frecuencia arbitraria a una respuesta plana.
    const auto peak=db[highest];
    const double hz=peak-low<0.05?0.:20.*std::pow(1000.,double(highest)/(db.size()-1));
    // El objetivo de Auto Preamp es -1 dB, con atenuación máxima de 24 dB.
    return {std::abs(peak)<0.05?0.:peak,hz,true,peak>=0.05,peak-preamp>23.+1e-9};
}
}
