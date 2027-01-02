#pragma once
#include <windows.h>
#include "studio_resources.h"

namespace studio_ui::brand {
// Use the same multi-resolution artwork as Explorer, at the actual pixel
// size of this header. A shared icon may reuse a different size on DPI changes.
inline void app_icon(HDC dc,int x,int y,int size) noexcept {
    if(size<=0)return;
    const auto icon=reinterpret_cast<HICON>(LoadImageW(GetModuleHandleW(nullptr),
        MAKEINTRESOURCEW(IDI_STUDIO_LOGO),IMAGE_ICON,size,size,LR_DEFAULTCOLOR));
    if(!icon)return;
    DrawIconEx(dc,x,y,icon,size,size,0,nullptr,DI_NORMAL);
    DestroyIcon(icon);
}
}
