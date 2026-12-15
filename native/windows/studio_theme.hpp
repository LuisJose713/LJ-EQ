#pragma once
#include <windows.h>

namespace studio_ui::carbon {
// One palette for Direct2D, GDI, native dialogs and the secondary workspace.
inline constexpr COLORREF
    canvas=RGB(20,22,25), panel=RGB(27,29,33), inset=RGB(15,17,20),
    raised=RGB(35,38,43), rule=RGB(51,55,61), outline=RGB(72,77,85),
    steel=RGB(91,96,104), silver=RGB(227,228,229), muted=RGB(173,178,186),
    disabled=RGB(133,138,146), bronze=RGB(200,169,127), light=RGB(233,205,166),
    pressed=RGB(169,139,101), active=RGB(50,43,35), hover=RGB(62,53,43),
    warning=RGB(245,184,104), overload=RGB(248,115,112), level=RGB(125,203,175);
}
