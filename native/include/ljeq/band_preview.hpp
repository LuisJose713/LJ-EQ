#pragma once
#include <ljeq/editor_model.hpp>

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
}
