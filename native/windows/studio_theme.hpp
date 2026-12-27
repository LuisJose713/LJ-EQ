#pragma once
#include <windows.h>

namespace studio_ui {
// Editing surfaces use ink on porcelain. Keep the scope and its scales
// independent so trace colors are never used for small text on a light panel.
namespace palette {
inline constexpr COLORREF
    canvas=RGB(233,237,243), panel=RGB(244,246,250), inset=RGB(252,253,254),
    rail=RGB(22,30,46), raised=RGB(226,232,241), rule=RGB(202,210,223),
    outline=RGB(166,179,198), steel=RGB(111,129,152), ink=RGB(21,32,51),
    muted=RGB(76,93,117), disabled=RGB(109,122,141),
    primary=RGB(34,79,201), strong=RGB(18,57,156), pressed=RGB(24,61,166),
    active=RGB(216,229,255), hover=RGB(207,220,243), selection=RGB(173,63,17),
    selected=RGB(255,230,210), pressed_surface=RGB(190,209,242),
    warning=RGB(157,61,12), overload=RGB(178,33,53), level=RGB(0,123,104);
}
namespace scope {
inline constexpr COLORREF
    canvas=RGB(15,22,35), inset=RGB(10,17,29), panel=RGB(25,36,55), raised=RGB(36,51,73),
    rule=RGB(48,64,87), outline=RGB(64,84,113), steel=RGB(104,126,151), muted=RGB(165,184,207),
    ink=RGB(238,245,255), disabled=RGB(121,141,168), active=RGB(40,62,98), hover=RGB(40,54,77),
    signal=RGB(122,231,255), selection=RGB(255,165,92), spectrum=RGB(102,149,255),
    reference=RGB(228,234,244), phase=RGB(203,170,255), warning=RGB(255,192,89),
    overload=RGB(255,105,118), level=RGB(98,222,182);
}
}
