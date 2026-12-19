#pragma once
#include <windows.h>
#include <windowsx.h>
#include <shellapi.h>
#include <cwchar>

namespace studio_ui {
inline constexpr UINT exit_studio=6344;
inline constexpr UINT show_studio=WM_APP+72;

// Only the UI thread owns this icon. A missing shell must never leave a
// hidden editor without an accessible way back in.
class StudioTray {
    static constexpr UINT callback=WM_APP+71,icon_id=1,open_command=1;
    const UINT taskbar_created=RegisterWindowMessageW(L"TaskbarCreated");
    decltype(&Shell_NotifyIconW) notify;
    bool installed=false,modern=false;
    static NOTIFYICONDATAW data(HWND window) noexcept {
        NOTIFYICONDATAW d{};
        d.cbSize=sizeof(d);d.hWnd=window;d.uID=icon_id;
        return d;
    }
    bool add(HWND window) noexcept {
        if(installed)return true;
        if(!taskbar_created)return false;
        auto d=data(window);
        d.uFlags=NIF_ICON|NIF_MESSAGE|NIF_TIP|NIF_SHOWTIP;
        d.uCallbackMessage=callback;
        d.hIcon=reinterpret_cast<HICON>(GetClassLongPtrW(window,GCLP_HICONSM));
        if(!d.hIcon)d.hIcon=LoadIconW(nullptr,IDI_APPLICATION);
        wcscpy_s(d.szTip,L"LJ-EQ Studio · Abrir ecualizador");
        if(!d.hIcon||!notify(NIM_ADD,&d))return false;
        installed=true;
        d.uVersion=NOTIFYICON_VERSION_4;
        modern=notify(NIM_SETVERSION,&d)!=FALSE;
        return true;
    }
    void menu(HWND window,WPARAM wp) noexcept {
        HMENU popup=CreatePopupMenu();
        if(!popup){restore(window);return;}
        AppendMenuW(popup,MF_STRING,open_command,L"Abrir LJ-EQ Studio");
        AppendMenuW(popup,MF_SEPARATOR,0,nullptr);
        AppendMenuW(popup,MF_STRING,exit_studio,L"Salir de LJ-EQ");
        SetMenuDefaultItem(popup,open_command,FALSE);
        POINT pt{GET_X_LPARAM(wp),GET_Y_LPARAM(wp)};
        if(!modern||(pt.x==-1&&pt.y==-1))GetCursorPos(&pt);
        SetForegroundWindow(window);
        const auto choice=TrackPopupMenu(popup,TPM_RIGHTBUTTON|TPM_RETURNCMD|TPM_NONOTIFY,
                                         pt.x,pt.y,0,window,nullptr);
        DestroyMenu(popup);PostMessageW(window,WM_NULL,0,0);
        if(choice==open_command)restore(window);
        else if(choice==exit_studio)PostMessageW(window,WM_COMMAND,exit_studio,0);
        else if(installed){auto d=data(window);notify(NIM_SETFOCUS,&d);}
    }
public:
    explicit StudioTray(decltype(&Shell_NotifyIconW) shell=Shell_NotifyIconW) noexcept:notify(shell){}
    void remove(HWND window) noexcept {
        if(!installed)return;
        installed=false;
        auto d=data(window);notify(NIM_DELETE,&d);
    }
    void minimize(HWND window) noexcept {
        if(installed&&!IsWindowVisible(window))return;
        // Use the editor's normal SIZE_MINIMIZED path to drop graphics
        // resources and pause visual updates without stopping playback.
        if(!IsIconic(window))ShowWindow(window,SW_MINIMIZE);
        if(IsIconic(window)&&add(window))ShowWindow(window,SW_HIDE);
    }
    void restore(HWND window) noexcept {
        ShowWindow(window,SW_RESTORE);
        if(IsWindowVisible(window))remove(window);
        SetForegroundWindow(window);
    }
    bool handle(HWND window,UINT msg,WPARAM wp,LPARAM lp) noexcept {
        if(msg==show_studio){restore(window);return true;}
        if(installed&&msg==taskbar_created){
            installed=false;
            if(!IsWindowVisible(window)&&!add(window))ShowWindow(window,SW_SHOWMINNOACTIVE);
            return true;
        }
        if(msg!=callback)return false;
        if(!installed||!IsWindowEnabled(window))return true;
        if((modern?HIWORD(lp):wp)!=icon_id)return true;
        switch(LOWORD(lp)){
        case NIN_SELECT:case NIN_KEYSELECT:case WM_LBUTTONUP:restore(window);break;
        case WM_CONTEXTMENU:menu(window,wp);break;
        case WM_RBUTTONUP:if(!modern)menu(window,wp);break;
        }
        return true;
    }
};
}
