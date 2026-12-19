#pragma once
#include <windows.h>

namespace studio_ui::palette {
// Signal, selection and clipping use distinct colors across all windows.
inline constexpr COLORREF
    canvas=RGB(18,21,26), panel=RGB(26,30,37), inset=RGB(11,14,19),
    rail=RGB(20,23,29), raised=RGB(39,45,54), rule=RGB(48,55,65),
    outline=RGB(67,77,92), steel=RGB(91,106,126), silver=RGB(242,246,251),
    reference=RGB(223,230,243), muted=RGB(176,189,207), disabled=RGB(132,147,165),
    aqua=RGB(91,226,205), light=RGB(171,250,235), pressed=RGB(56,187,166),
    active=RGB(24,61,61), hover=RGB(50,65,78), selection=RGB(255,192,116),
    selected=RGB(64,47,33), pressed_surface=RGB(32,48,61), spectrum=RGB(133,164,252),
    warning=RGB(255,199,122), overload=RGB(255,127,141), level=RGB(92,226,183);
}
