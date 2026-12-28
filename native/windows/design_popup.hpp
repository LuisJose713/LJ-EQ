#pragma once
#include <windows.h>
#include <windowsx.h>
#include <algorithm>
#include <memory>
#include <string>
#include <vector>
#include "design_gfx.hpp"

// Drop-down and context menus drawn like the design: rounded, shadowed and
// scaled with the window. Each popup is a layered window with per-pixel alpha;
// the owner keeps the keyboard focus while track() runs its modal loop.
namespace studio_ui::popup {
struct Item {
    std::wstring label,shortcut;
    UINT command=0;
    bool checked=false,enabled=true,separator=false;
    std::vector<Item> children;
};
struct Style {
    double scale=1;          // pixels per design unit
    double width=276;        // design units
    double row=30,radius=12;
    std::wstring title;      // context menus show a small heading
};

namespace detail {
inline constexpr double pad=6,margin=44,separator_height=9,title_height=23;
struct Popup {
    HWND window=nullptr;
    const std::vector<Item>* items=nullptr;
    Style style;
    gfx::Dib surface;
    int x=0,y=0,w=0,h=0;     // window rectangle in screen pixels
    double content=0,view=0,scroll=0;
    int hot=-1;
    ~Popup(){if(window)DestroyWindow(window);}
    double row_height(const Item& item)const{return item.separator?separator_height:style.row;}
    double top_of(int index)const{
        double at=pad+(style.title.empty()?0:title_height);
        for(int i=0;i<index;++i)at+=row_height((*items)[i]);
        return at;
    }
    // Index under a screen point, -1 elsewhere inside the box, -2 outside.
    int hit(POINT p)const{
        const double ux=(p.x-x)/style.scale-margin,uy=(p.y-y)/style.scale-margin;
        if(ux<0||ux>=style.width||uy<0||uy>=view)return -2;
        for(int i=0;i<int(items->size());++i){
            const double at=top_of(i)-scroll;
            if(uy>=at&&uy<at+row_height((*items)[i]))return (*items)[i].separator?-1:i;
        }
        return -1;
    }
    RECT row_rect(int index)const{
        const double at=top_of(index)-scroll;
        return {x+LONG((margin+pad)*style.scale),y+LONG((margin+at)*style.scale),
                x+LONG((margin+style.width-pad)*style.scale),y+LONG((margin+at+style.row)*style.scale)};
    }
    void render(gfx::Gfx& g){
        if(!surface.ensure(w,h))return;
        std::fill_n(surface.bits(),size_t(w)*size_t(h),0u);
        const RECT all{0,0,w,h};
        if(!g.begin(surface.dc(),all,style.scale))return;
        const auto& t=studio_ui::design;
        const ljeq::design::Rect box{margin,margin,style.width,view};
        for(int i=16;i>0;--i){
            const double grow=30.*i/16;
            g.fill_round({box.x-grow*.7,box.y+14-grow*.5,box.w+grow*1.4,box.h+grow},style.radius+grow,
                         t.shadow.alpha(t.shadow_alpha/14.f));
        }
        g.fill_round(box,style.radius,t.pop);
        g.border(box,style.radius,t.ink.alpha(.1f));
        g.clip({box.x,box.y+2,box.w,box.h-4});
        if(!style.title.empty())
            g.text(style.title.c_str(),{box.x+pad+8,box.y+pad-scroll,box.w-pad*2-16,title_height-4},{gfx::Face::mono,11.f,0.f},t.acc);
        for(int i=0;i<int(items->size());++i){
            const auto& item=(*items)[i];
            const double at=box.y+top_of(i)-scroll;
            if(item.separator){g.hline(box.x+pad+6,box.right()-pad-6,at+separator_height/2,t.ink.alpha(.1f));continue;}
            const ljeq::design::Rect r{box.x+pad,at,box.w-pad*2,style.row};
            const float k=item.enabled?1.f:.3f;
            if(i==hot&&item.enabled)g.fill_round(r,7,t.ink.alpha(.08f));
            if(item.checked)g.icon("M1 5.5l2.8 2.8L9 2.2",r.x+8,r.cy()-5,1,t.acc.fade(k),1.6);
            const double side=item.shortcut.empty()?0:g.measure(item.shortcut.c_str(),{gfx::Face::mono,11.f,0.f})+8;
            g.text(item.label.c_str(),{r.x+26,r.y,r.w-34-side-(item.children.empty()?0:12),r.h},{gfx::Face::sans,12.f,0.f},t.text.fade(k));
            if(!item.shortcut.empty())
                g.text(item.shortcut.c_str(),{r.right()-8-side,r.y,side,r.h},{gfx::Face::mono,11.f,0.f},t.mut.fade(k),gfx::Align::right);
            if(!item.children.empty())g.icon("M0 0l4 4-4 4",r.right()-13,r.cy()-4,1,t.mut.fade(k),1.3);
        }
        g.unclip();
        g.end();
        POINT position{x,y},origin{0,0};SIZE size{w,h};
        BLENDFUNCTION blend{AC_SRC_OVER,0,255,AC_SRC_ALPHA};
        UpdateLayeredWindow(window,nullptr,&position,&size,surface.dc(),&origin,0,&blend,ULW_ALPHA);
    }
};
inline const wchar_t* window_class(){
    static const wchar_t* name=[]{
        WNDCLASSEXW wc{};wc.cbSize=sizeof(wc);wc.lpfnWndProc=DefWindowProcW;
        wc.hInstance=GetModuleHandleW(nullptr);wc.hCursor=LoadCursorW(nullptr,IDC_ARROW);
        wc.lpszClassName=L"LJEQPopupMenu";
        RegisterClassExW(&wc);
        return L"LJEQPopupMenu";
    }();
    return name;
}
inline std::unique_ptr<Popup> open(HWND owner,const std::vector<Item>& items,const Style& style,POINT anchor,
                                   const RECT* parent_row,bool above){
    auto p=std::make_unique<Popup>();
    p->items=&items;p->style=style;
    double content=pad*2+(style.title.empty()?0:title_height);
    for(const auto& item:items)content+=p->row_height(item);
    p->content=content;
    MONITORINFO mi{sizeof(mi)};
    GetMonitorInfoW(MonitorFromPoint(anchor,MONITOR_DEFAULTTONEAREST),&mi);
    const auto& work=mi.rcWork;
    const double available=(work.bottom-work.top)/style.scale-16;
    p->view=std::min(content,std::max(style.row*3,available));
    const int box_w=int(std::ceil(style.width*style.scale)),box_h=int(std::ceil(p->view*style.scale));
    const int edge=int(std::ceil(margin*style.scale));
    int bx=anchor.x,by=anchor.y;
    if(parent_row){
        bx=parent_row->right+int(4*style.scale);
        by=parent_row->top-int(pad*style.scale);
        if(bx+box_w>work.right)bx=parent_row->left-box_w-int(4*style.scale);
    }else if(above)by=anchor.y-box_h;
    bx=std::clamp<int>(bx,work.left,std::max<int>(work.left,work.right-box_w));
    by=std::clamp<int>(by,work.top,std::max<int>(work.top,work.bottom-box_h));
    p->x=bx-edge;p->y=by-edge;p->w=box_w+edge*2;p->h=box_h+edge*2;
    p->window=CreateWindowExW(WS_EX_LAYERED|WS_EX_TOOLWINDOW|WS_EX_TOPMOST|WS_EX_NOACTIVATE,window_class(),L"",
        WS_POPUP,p->x,p->y,p->w,p->h,owner,nullptr,GetModuleHandleW(nullptr),nullptr);
    if(!p->window)return nullptr;
    return p;
}
}

// Returns the chosen command, or 0 when dismissed. `items` must not change
// while the menu is open.
inline UINT track(HWND owner,const std::vector<Item>& items,const Style& style,POINT anchor,bool above=false){
    static bool active=false;
    if(active||items.empty())return 0;
    auto& g=gfx::shared();
    if(!g.initialize())return 0;
    std::vector<std::unique_ptr<detail::Popup>> stack;
    if(auto root=detail::open(owner,items,style,anchor,nullptr,above))stack.push_back(std::move(root));
    else return 0;
    active=true;
    const auto paint=[&](detail::Popup& p){p.render(g);};
    paint(*stack[0]);
    ShowWindow(stack[0]->window,SW_SHOWNOACTIVATE);
    SetCapture(stack[0]->window);
    const HWND capture=stack[0]->window;
    UINT result=0;bool done=false,armed=false;
    const auto close_from=[&](size_t depth){while(stack.size()>depth)stack.pop_back();};
    const auto open_child=[&](size_t level,int index){
        close_from(level+1);
        auto& parent=*stack[level];
        const auto& item=(*parent.items)[index];
        if(item.children.empty()||!item.enabled)return;
        Style child=style;child.title.clear();child.width=std::max(214.,style.width-30);
        const RECT row=parent.row_rect(index);
        if(auto next=detail::open(owner,item.children,child,{row.right,row.top},&row,false)){
            paint(*next);ShowWindow(next->window,SW_SHOWNOACTIVATE);
            stack.push_back(std::move(next));
        }
    };
    const auto hover=[&](size_t level,int index){
        auto& p=*stack[level];
        if(p.hot==index)return;
        p.hot=index;paint(p);
        if(index>=0)open_child(level,index);
    };
    const auto choose=[&](size_t level,int index){
        const auto& item=(*stack[level]->items)[index];
        if(!item.enabled)return;
        if(!item.children.empty()){open_child(level,index);return;}
        result=item.command;done=true;
    };
    const auto step=[&](int direction){
        auto& p=*stack.back();
        const int n=int(p.items->size());
        int i=p.hot;
        for(int k=0;k<n;++k){
            i=(i+direction+n)%n;
            if(i<0)i=n-1;
            const auto& item=(*p.items)[i];
            if(!item.separator&&item.enabled)break;
        }
        p.hot=i;
        const double top=p.top_of(i);
        if(top-p.scroll<detail::pad)p.scroll=top-detail::pad;
        if(top+p.style.row-p.scroll>p.view-detail::pad)p.scroll=top+p.style.row+detail::pad-p.view;
        p.scroll=std::clamp(p.scroll,0.,std::max(0.,p.content-p.view));
        paint(p);
    };
    const auto level_at=[&](POINT p,int& index){
        for(size_t i=stack.size();i-->0;){
            const int hit=stack[i]->hit(p);
            if(hit!=-2){index=hit;return int(i);}
        }
        index=-1;return -1;
    };
    MSG msg{};
    while(!done){
        if(GetCapture()!=capture||!IsWindow(owner))break;
        const BOOL got=GetMessageW(&msg,nullptr,0,0);
        if(got<=0){if(!got)PostQuitMessage(int(msg.wParam));break;}
        switch(msg.message){
        case WM_MOUSEMOVE:case WM_NCMOUSEMOVE:{
            POINT at{};GetCursorPos(&at);
            int index=-1;const int level=level_at(at,index);
            if(level>=0){armed=true;hover(size_t(level),index);}
            continue;
        }
        case WM_LBUTTONDOWN:case WM_RBUTTONDOWN:case WM_NCLBUTTONDOWN:case WM_NCRBUTTONDOWN:case WM_LBUTTONDBLCLK:{
            POINT at{};GetCursorPos(&at);
            int index=-1;
            if(level_at(at,index)<0)done=true;
            else armed=true;
            continue;
        }
        case WM_LBUTTONUP:case WM_RBUTTONUP:{
            POINT at{};GetCursorPos(&at);
            int index=-1;const int level=level_at(at,index);
            if(level>=0&&index>=0&&armed)choose(size_t(level),index);
            armed=true;
            continue;
        }
        case WM_MOUSEWHEEL:{
            auto& p=*stack.back();
            p.scroll=std::clamp(p.scroll-GET_WHEEL_DELTA_WPARAM(msg.wParam)/120.*p.style.row*2,0.,std::max(0.,p.content-p.view));
            paint(p);continue;
        }
        case WM_KEYDOWN:case WM_SYSKEYDOWN:
            if(msg.wParam==VK_ESCAPE){if(stack.size()>1)close_from(stack.size()-1);else done=true;}
            else if(msg.wParam==VK_DOWN)step(1);
            else if(msg.wParam==VK_UP)step(-1);
            else if(msg.wParam==VK_LEFT&&stack.size()>1)close_from(stack.size()-1);
            else if(msg.wParam==VK_RIGHT&&stack.back()->hot>=0){
                open_child(stack.size()-1,stack.back()->hot);
                if(stack.back()->hot<0)step(1);
            }else if((msg.wParam==VK_RETURN||msg.wParam==VK_SPACE)&&stack.back()->hot>=0){
                choose(stack.size()-1,stack.back()->hot);
                if(!done&&stack.back()->hot<0)step(1);
            }else if(msg.wParam==VK_MENU||msg.wParam==VK_F10)done=true;
            continue;
        case WM_KEYUP:case WM_CHAR:case WM_SYSKEYUP:case WM_SYSCHAR:continue;
        default:break;
        }
        TranslateMessage(&msg);DispatchMessageW(&msg);
        if(GetForegroundWindow()!=owner&&GetActiveWindow()!=owner&&msg.message==WM_ACTIVATEAPP)done=true;
    }
    if(GetCapture()==capture)ReleaseCapture();
    stack.clear();
    active=false;
    return result;
}

// ---- Conversion of the existing Win32 menus --------------------------------
inline std::wstring plain_label(const std::wstring& raw,std::wstring& shortcut){
    std::wstring text;shortcut.clear();
    const auto tab=raw.find(L'\t');
    if(tab!=std::wstring::npos)shortcut=raw.substr(tab+1);
    const auto end=tab==std::wstring::npos?raw.size():tab;
    for(size_t i=0;i<end;++i){
        if(raw[i]==L'&'){
            if(i+1<end&&raw[i+1]==L'&'){text+=L'&';++i;}
            continue;
        }
        text+=raw[i];
    }
    return text;
}
}
