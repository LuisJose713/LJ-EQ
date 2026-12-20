#pragma once
#include <windows.h>

namespace studio_ui::palette {
// Signal, selection and clipping use distinct colors across all windows.
inline constexpr COLORREF
    canvas=RGB(20,21,24), panel=RGB(30,31,35), inset=RGB(13,14,17),
    rail=RGB(17,18,21), raised=RGB(45,47,53), rule=RGB(56,58,64),
    outline=RGB(78,81,89), steel=RGB(111,115,126), silver=RGB(247,246,241),
    reference=RGB(235,235,246), muted=RGB(181,184,192), disabled=RGB(142,145,154),
    aqua=RGB(255,197,92), light=RGB(255,228,170), pressed=RGB(221,154,54),
    active=RGB(67,52,32), hover=RGB(61,63,71), selection=RGB(96,226,208),
    selected=RGB(28,63,62), pressed_surface=RGB(44,43,40), spectrum=RGB(145,158,244),
    warning=RGB(255,156,99), overload=RGB(255,103,120), level=RGB(111,225,151);
}
