#pragma once
#include <ljeq/engine.hpp>
#include <ljeq/response_precision.hpp>
#include <algorithm>
#include <array>
#include <memory>
#include <new>
#include <span>

namespace ljeq {
// Solo para la interfaz. La rejilla depende de la resolución y del formato
// de salida. Cada filtro se invalida por sus coeficientes, nunca por su índice
// de selección, el nombre del perfil o el canal mostrado.
class EditorCurveCache {
    struct Row {
        Coeff filter{};
        bool valid=false,has_phase=false;
    };
    std::array<Row,max_stages> rows{};
    std::unique_ptr<ResponsePoint[]> grid;
    std::unique_ptr<ResponseValue[]> samples;
    std::size_t size=0;
    double rate=0;

    bool prepare_grid(std::size_t n,double fs) noexcept {
        if(n==size&&fs==rate)return true;
        if(n!=size){
            auto points=std::unique_ptr<ResponsePoint[]>(new(std::nothrow) ResponsePoint[n]);
            auto values=std::unique_ptr<ResponseValue[]>(new(std::nothrow) ResponseValue[n*max_stages]);
            if(!points||!values)return false;
            grid=std::move(points);
            samples=std::move(values);
        }
        for(std::size_t i=0;i<n;++i){
            const double hz=20*std::pow(1000.,double(i)/(n-1));
            grid[i]=ResponsePoint::at(2*std::numbers::pi*hz/fs);
        }
        size=n;
        rate=fs;
        rows={};
        return true;
    }
public:
    void release() noexcept {
        grid.reset();
        samples.reset();
        size=0;
    }
    bool render(const Prepared& p,std::span<double> db,std::span<double> phase) noexcept {
        if(db.size()<2||db.size()>4096||(!phase.empty()&&phase.size()!=db.size())||
           p.count>max_stages||!(p.rate>=44100&&p.rate<=192000)||!prepare_grid(db.size(),p.rate))return false;
        const bool show_phase=!phase.empty();
        // Sumar siempre en el orden original evita acumular errores al arrastrar.
        std::fill(db.begin(),db.end(),20*std::log10(p.gain));
        std::fill(phase.begin(),phase.end(),0.);
        for(std::size_t j=0;j<p.count;++j){
            const auto& filter=p.stages[j];
            if(filter==Coeff{})continue;
            auto& row=rows[j];
            auto* values=samples.get()+j*size;
            if(!row.valid||row.filter!=filter||(show_phase&&!row.has_phase)){
                row.valid=false;
                for(std::size_t i=0;i<size;++i)
                    if(!evaluate_biquad(filter,grid[i],show_phase,values[i]))return false;
                row={filter,true,show_phase};
            }
            for(std::size_t i=0;i<size;++i)db[i]+=values[i].db;
            if(show_phase)for(std::size_t i=0;i<size;++i)phase[i]+=values[i].phase;
        }
        for(auto& angle:phase)angle=std::remainder(angle*180./std::numbers::pi,360.);
        return true;
    }
};
}
