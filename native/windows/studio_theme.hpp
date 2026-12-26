#pragma once
#include <windows.h>

namespace studio_ui::palette {
// Signal, selection and clipping use distinct colors across all windows.
inline constexpr COLORREF
    canvas=RGB(17,21,26), panel=RGB(26,31,38), inset=RGB(13,17,22),
    rail=RGB(20,24,30), raised=RGB(37,44,53), rule=RGB(48,56,67),
    outline=RGB(67,79,92), steel=RGB(103,119,137), silver=RGB(232,238,244),
    reference=RGB(222,226,236), muted=RGB(155,170,187), disabled=RGB(123,138,153),
    aqua=RGB(88,224,203), light=RGB(177,246,231), pressed=RGB(57,181,166),
    active=RGB(26,58,59), hover=RGB(47,57,68), selection=RGB(255,189,109),
    selected=RGB(65,49,33), pressed_surface=RGB(24,33,41), spectrum=RGB(121,155,197),
    phase=RGB(188,169,237), warning=RGB(255,182,96), overload=RGB(255,103,112), level=RGB(91,212,184);
}
