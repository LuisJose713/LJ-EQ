#pragma once
#include <algorithm>
#include <cmath>
namespace ljeq {
// All dimensions in DIPs. Both drawing paths use the actual USER32 item
// rectangle, which can be wider than the owner-drawn measurement.
// Keep mnemonic visibility identical in Direct2D and GDI menu rendering.
inline constexpr bool hide_mnemonics(bool bar,bool always_cues,bool alt_down,bool no_accel) noexcept {
    return bar?(!always_cues&&!alt_down):no_accel;
}
struct MenuStyle {
    static constexpr int bar_height=30,popup_height=28;
    static constexpr int inset=8,icon_size=16,icon_gap=6;
    // Keep the icon/text group optically balanced inside USER32's bar item.
    static constexpr int bar_left=inset+icon_size+icon_gap,bar_right=10;
    static constexpr int popup_left=30,popup_right=26,shortcut_gap=28,text_reserve=2;
    static constexpr int key_padding=6,key_height=20;
    static_assert(shortcut_gap>=key_padding*2+10&&popup_right>=key_padding+16);
    static constexpr int padding(bool bar){return bar?bar_left+bar_right:popup_left+popup_right;}
    static constexpr int height(bool bar){return bar?bar_height:popup_height;}
    static int width(bool bar,float label,float shortcut=0) noexcept {
        return padding(bar)+text_reserve+static_cast<int>(std::ceil(label+shortcut))+
            (shortcut>0?shortcut_gap:0);
    }
    // Split any extra system spacing on either side of the icon/text group.
    static float offset(float actual,float measured) noexcept {
        return std::max(0.f,(actual-measured)*.5f);
    }
};
}
