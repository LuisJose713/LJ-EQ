#pragma once
#include <windows.h>

namespace studio_ui::palette {
// Signal, selection and clipping use distinct colors across all windows.
inline constexpr COLORREF
    canvas=RGB(13,18,25), panel=RGB(21,28,38), inset=RGB(10,15,22),
    rail=RGB(16,22,30), raised=RGB(31,41,54), rule=RGB(39,50,65),
    outline=RGB(58,73,95), steel=RGB(82,101,128), silver=RGB(238,244,252),
    reference=RGB(222,229,242), muted=RGB(171,187,205), disabled=RGB(121,139,163),
    aqua=RGB(85,225,213), light=RGB(153,248,238), pressed=RGB(45,171,166),
    active=RGB(22,57,66), hover=RGB(41,62,80), selection=RGB(255,183,105),
    selected=RGB(58,44,37), pressed_surface=RGB(26,44,63), spectrum=RGB(115,148,240),
    warning=RGB(255,193,107), overload=RGB(255,113,127), level=RGB(82,225,186);
}
