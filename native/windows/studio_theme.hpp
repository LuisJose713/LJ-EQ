#pragma once
#include <windows.h>

namespace studio_ui::palette {
// Signal, selection and clipping use distinct colors across all windows.
inline constexpr COLORREF
    canvas=RGB(13,19,30), panel=RGB(21,30,46), inset=RGB(8,14,24),
    rail=RGB(10,16,27), raised=RGB(34,47,68), rule=RGB(43,58,80),
    outline=RGB(66,87,112), steel=RGB(92,115,144), silver=RGB(242,247,255),
    reference=RGB(226,232,250), muted=RGB(164,183,207), disabled=RGB(130,148,172),
    aqua=RGB(86,212,255), light=RGB(185,238,255), pressed=RGB(54,168,214),
    active=RGB(20,59,83), hover=RGB(44,66,92), selection=RGB(255,175,98),
    selected=RGB(67,45,33), pressed_surface=RGB(28,45,68), spectrum=RGB(150,148,255),
    warning=RGB(255,211,116), overload=RGB(255,122,143), level=RGB(84,224,185);
}
