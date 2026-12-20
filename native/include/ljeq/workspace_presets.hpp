#pragma once
#include <ljeq/workspace_visibility.hpp>
namespace ljeq {
// Stable four-bit UI-only visibility mask, shared conceptually with macOS.
constexpr unsigned workspace_mask(WorkspaceVisibility v) noexcept {
    return unsigned(v.spectrum)|unsigned(v.meters)*2u|unsigned(v.frequencies)*4u|unsigned(v.gain_labels)*8u;
}
constexpr bool valid_workspace_mask(int mask) noexcept {return mask>=0&&mask<=15;}
constexpr WorkspaceVisibility workspace_from_mask(unsigned mask,WorkspaceVisibility current={}) noexcept {
    return {bool(mask&1u),bool(mask&2u),bool(mask&4u),bool(mask&8u),current.curve_only,current.reference_overlay,current.sidebar,current.band_panel};
}
constexpr unsigned workspace_minimal=0,workspace_balanced=1,workspace_professional=15;
// A saved slot is valid only if its canonical serialization matches exactly.
inline bool decode_saved_workspace(std::string_view raw,WorkspaceVisibility& out){
    auto candidate=WorkspaceVisibility::decode(raw);
    if(candidate.encode()!=raw)return false;
    out=candidate;return true;
}
}
