#pragma once
#include <ljeq/editor_model.hpp>
#include <array>
#include <vector>

namespace ljeq {
// Display only. Reuse the editor's rate and filter definitions without
// submitting a profile, changing the dirty flag, or auditioning the band.
inline bool band_preview(const EditorModel& source,unsigned band,std::span<double> db) noexcept {
    auto s=source.draft();
    if(s.bypass||band>=s.count||!s.bands[band].enabled)return false;
    s.preamp_db=0;
    for(unsigned i=0;i<s.count;++i)if(i!=band)s.bands[i].enabled=0;
    auto visual=source;
    return visual.edit(s)&&visual.curve(db);
}

// A disabled band has no trace. Keep the other traces in band order and
// reuse the storage across frames, including when bypass is toggled.
using BandTrace=std::array<double,321>;
inline bool active_band_previews(const EditorModel& source,std::vector<BandTrace>& traces){
    traces.clear();
    const auto& s=source.draft();
    if(s.bypass)return true;
    traces.reserve(s.count);
    for(unsigned i=0;i<s.count;++i){
        if(!s.bands[i].enabled)continue;
        if(!band_preview(source,i,traces.emplace_back())){
            traces.clear();
            return false;
        }
    }
    return true;
}
}
