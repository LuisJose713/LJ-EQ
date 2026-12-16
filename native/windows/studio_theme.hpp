#pragma once
#include <windows.h>

namespace studio_ui::palette {
// Signal, selection and clipping use distinct colors across all windows.
inline constexpr COLORREF
    canvas=RGB(12,17,26), panel=RGB(20,27,40), inset=RGB(10,15,24),
    rail=RGB(15,21,32), raised=RGB(29,39,56), rule=RGB(40,52,72),
    outline=RGB(58,73,95), steel=RGB(82,101,128), silver=RGB(238,244,252),
    muted=RGB(160,178,201), disabled=RGB(121,139,163),
    aqua=RGB(85,225,213), light=RGB(153,248,238), pressed=RGB(45,171,166),
    active=RGB(22,57,66), hover=RGB(35,55,76), selection=RGB(255,183,105),
    selected=RGB(58,44,37), pressed_surface=RGB(26,44,63), spectrum=RGB(115,148,240),
    warning=RGB(255,193,107), overload=RGB(255,113,127), level=RGB(82,225,186);
}
