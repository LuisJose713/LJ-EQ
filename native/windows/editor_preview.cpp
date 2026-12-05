// Native offline editor preview. No device activation, capture or playback.
#include <windows.h>
#include <ljeq/editor_model.hpp>
#include <array>
#include <string>
#include <cwchar>
#include <cwctype>
#include <cerrno>
#include <algorithm>

namespace {
constexpr UINT count_id=100,list_id=101,kind_id=102,hz_id=103,gain_id=104,q_id=105,slope_id=106,enable_id=107,preamp_id=108,bypass_id=109,apply_id=110,flat_id=111;
constexpr COLORREF bg=RGB(17,22,29), panel=RGB(25,33,43), grid=RGB(48,63,76), fg=RGB(226,234,240), muted=RGB(151,169,184), accent=RGB(52,211,184);
struct App {
    ljeq::EditorModel model;
    HWND count{},list{},kind{},hz{},gain{},q{},slope{},enabled{},preamp{},bypass{},apply{},flat{},status{};
    std::array<HWND,6> labels{};
    HBRUSH background=CreateSolidBrush(bg);
    unsigned selected=0;
    ~App(){if(background)DeleteObject(background);}
    App()=default;
    App(const App&)=delete;
    App& operator=(const App&)=delete;
};
HWND control(HWND parent,const wchar_t* cls,const wchar_t* title,DWORD style,UINT id=0,DWORD ex=0){
    auto h=CreateWindowExW(ex,cls,title,WS_CHILD|WS_VISIBLE|style,0,0,1,1,parent,reinterpret_cast<HMENU>(static_cast<INT_PTR>(id)),GetModuleHandleW(nullptr),nullptr);
    if(h)SendMessageW(h,WM_SETFONT,reinterpret_cast<WPARAM>(GetStockObject(DEFAULT_GUI_FONT)),FALSE);
    return h;
}
void place(HWND h,int x,int y,int w,int height){MoveWindow(h,x,y,w,height,TRUE);}
void set_number(HWND h,double value){wchar_t text[64]{};swprintf_s(text,L"%.6g",value);SetWindowTextW(h,text);}
bool number(HWND h,double& value){
    wchar_t text[64]{};const int len=GetWindowTextLengthW(h);
    if(len<=0||len>=64||GetWindowTextW(h,text,64)!=len)return false;
    wchar_t* end=nullptr;errno=0;const double x=std::wcstod(text,&end);
    if(end==text||errno==ERANGE||!std::isfinite(x))return false;
    while(*end&&std::iswspace(*end))++end;
    if(*end)return false;
    value=x;return true;
}
const wchar_t* kind_name(unsigned k){return k==LJEQ_LOW?L"Low shelf":k==LJEQ_HIGH?L"High shelf":L"Bell";}
void fields(App& a){
    const auto& s=a.model.draft();const auto& b=s.bands[a.selected];
    SendMessageW(a.kind,CB_SETCURSEL,b.kind,0);
    set_number(a.hz,b.hz);set_number(a.gain,b.gain_db);set_number(a.q,b.q);set_number(a.slope,b.slope);
    SendMessageW(a.enabled,BM_SETCHECK,b.enabled?BST_CHECKED:BST_UNCHECKED,0);
    set_number(a.preamp,s.preamp_db);SendMessageW(a.bypass,BM_SETCHECK,s.bypass?BST_CHECKED:BST_UNCHECKED,0);
}
void refresh(HWND hwnd,App& a){
    const auto& s=a.model.draft();a.selected=std::min(a.selected,s.count-1);
    SendMessageW(a.count,CB_SETCURSEL,s.count-5,0);
    SendMessageW(a.list,LB_RESETCONTENT,0,0);
    for(unsigned i=0;i<s.count;++i){
        const auto& b=s.bands[i];wchar_t line[128]{};
        swprintf_s(line,L"%02u   %7.0f Hz   %+6.1f dB   %ls%ls",i+1,b.hz,b.gain_db,kind_name(b.kind),b.enabled?L"":L" (off)");
        SendMessageW(a.list,LB_ADDSTRING,0,reinterpret_cast<LPARAM>(line));
    }
    SendMessageW(a.list,LB_SETCURSEL,a.selected,0);fields(a);InvalidateRect(hwnd,nullptr,TRUE);
}
bool create(HWND hwnd,App& a){
    ljeq_settings_v1 initial{};
    if(ljeq_defaults(&initial,sizeof(initial))!=LJEQ_OK||!a.model.bind(48000,initial))return false;
    a.count=control(hwnd,L"COMBOBOX",L"",CBS_DROPDOWNLIST|WS_TABSTOP|WS_VSCROLL,count_id);
    a.list=control(hwnd,L"LISTBOX",L"",LBS_NOTIFY|LBS_NOINTEGRALHEIGHT|WS_TABSTOP|WS_VSCROLL,list_id,WS_EX_CLIENTEDGE);
    a.kind=control(hwnd,L"COMBOBOX",L"",CBS_DROPDOWNLIST|WS_TABSTOP,kind_id);
    auto edit=[&](UINT id){return control(hwnd,L"EDIT",L"",ES_AUTOHSCROLL|WS_TABSTOP,id,WS_EX_CLIENTEDGE);};
    a.hz=edit(hz_id);a.gain=edit(gain_id);a.q=edit(q_id);a.slope=edit(slope_id);a.preamp=edit(preamp_id);
    a.enabled=control(hwnd,L"BUTTON",L"Band enabled",BS_AUTOCHECKBOX|WS_TABSTOP,enable_id);
    a.bypass=control(hwnd,L"BUTTON",L"EQ bypass",BS_AUTOCHECKBOX|WS_TABSTOP,bypass_id);
    a.apply=control(hwnd,L"BUTTON",L"Apply to preview",BS_PUSHBUTTON|WS_TABSTOP,apply_id);
    a.flat=control(hwnd,L"BUTTON",L"Reset bands",BS_PUSHBUTTON|WS_TABSTOP,flat_id);
    a.status=control(hwnd,L"STATIC",L"Offline preview | No audio device active",SS_LEFT);
    const wchar_t* names[]={L"Filter type",L"Frequency (Hz)",L"Gain (dB)",L"Q",L"Shelf slope",L"Preamp (dB)"};
    for(unsigned i=0;i<6;++i)a.labels[i]=control(hwnd,L"STATIC",names[i],SS_LEFT);
    for(auto h:{a.count,a.list,a.kind,a.hz,a.gain,a.q,a.slope,a.enabled,a.preamp,a.bypass,a.apply,a.flat,a.status})if(!h)return false;
    for(auto h:a.labels)if(!h)return false;
    for(unsigned n=5;n<=12;++n){auto s=std::to_wstring(n)+L" bands";SendMessageW(a.count,CB_ADDSTRING,0,reinterpret_cast<LPARAM>(s.c_str()));}
    for(unsigned n=0;n<3;++n)SendMessageW(a.kind,CB_ADDSTRING,0,reinterpret_cast<LPARAM>(kind_name(n)));
    refresh(hwnd,a);return true;
}
void layout(HWND hwnd,App& a){
    RECT r{};GetClientRect(hwnd,&r);const int w=r.right,h=r.bottom;
    const int y=std::max(330,h-248),lw=std::max(290,w/2-35),x=lw+42,rw=std::max(210,w-x-24);
    place(a.count,w-158,25,134,240);place(a.list,24,y,lw,188);
    const int col=(rw-12)/2;
    HWND editors[]={a.kind,a.hz,a.gain,a.q,a.slope,a.preamp};
    for(int i=0;i<6;++i){
        const int cx=x+(i%2)*(col+12),cy=y+(i/2)*45;
        place(a.labels[i],cx,cy,col,17);place(editors[i],cx,cy+18,col,i==0?140:24);
    }
    place(a.enabled,x,y+138,col,24);place(a.bypass,x+col+12,y+138,col,24);
    place(a.apply,x,y+166,col,28);place(a.flat,x+col+12,y+166,col,28);
    place(a.status,24,h-31,w-48,23);
}
void text(HDC dc,int x,int y,const wchar_t* s,COLORREF c){
    SetBkMode(dc,TRANSPARENT);SetTextColor(dc,c);TextOutW(dc,x,y,s,static_cast<int>(std::wcslen(s)));
}
void line(HDC dc,int x,int y,int x2,int y2,COLORREF c,int width=1){
    HPEN pen=CreatePen(PS_SOLID,width,c);if(!pen)return;
    auto old=SelectObject(dc,pen);MoveToEx(dc,x,y,nullptr);LineTo(dc,x2,y2);SelectObject(dc,old);DeleteObject(pen);
}
void paint(HWND hwnd,App& a){
    PAINTSTRUCT ps{};auto dc=BeginPaint(hwnd,&ps);RECT r{};GetClientRect(hwnd,&r);
    auto oldfont=SelectObject(dc,GetStockObject(DEFAULT_GUI_FONT));
    text(dc,24,18,L"LJ-EQ STUDIO   /   PARAMETRIC EDITOR",fg);
    text(dc,24,39,L"48 kHz reference  |  Offline response preview  |  No audio output",muted);
    const int left=65,right=r.right-30,top=83,bottom=std::max(330,static_cast<int>(r.bottom)-248)-43;
    if(right>left&&bottom>top){
        RECT graph{left,top,right,bottom};auto brush=CreateSolidBrush(panel);if(brush){FillRect(dc,&graph,brush);DeleteObject(brush);}
        const auto px=[&](double hz){return left+static_cast<int>((right-left)*std::log10(hz/20)/3);};
        const auto py=[&](double db){return top+static_cast<int>((bottom-top)*(24-std::clamp(db,-24.,24.))/48);};
        for(int db=-24;db<=24;db+=6){const int y=py(db);line(dc,left,y,right,y,db?grid:muted);wchar_t label[24]{};swprintf_s(label,L"%+d",db);text(dc,24,y-7,label,muted);}
        for(double hz:{20.,50.,100.,200.,500.,1000.,2000.,5000.,10000.,20000.}){
            const int x=px(hz);line(dc,x,top,x,bottom,grid);wchar_t label[24]{};if(hz>=1000)swprintf_s(label,L"%.0fk",hz/1000);else swprintf_s(label,L"%.0f",hz);text(dc,x-8,bottom+5,label,muted);
        }
        std::array<double,601> curve{};
        if(a.model.curve(curve)){
            std::array<POINT,601> points{};for(unsigned i=0;i<points.size();++i)points[i]={left+static_cast<LONG>((right-left)*double(i)/(points.size()-1)),py(curve[i])};
            auto pen=CreatePen(PS_SOLID,2,accent);if(pen){auto old=SelectObject(dc,pen);Polyline(dc,points.data(),static_cast<int>(points.size()));SelectObject(dc,old);DeleteObject(pen);}
            const auto& b=a.model.draft().bands[a.selected];line(dc,px(b.hz),top,px(b.hz),bottom,accent);
        }
        text(dc,left,bottom+23,L"Static EQ + preamp response (dB) | display limited to +/-24 dB",muted);
    }
    SelectObject(dc,oldfont);EndPaint(hwnd,&ps);
}
void apply(HWND hwnd,App& a){
    auto s=a.model.draft();auto& b=s.bands[a.selected];
    const auto k=SendMessageW(a.kind,CB_GETCURSEL,0,0);
    if(k<0||k>2||!number(a.hz,b.hz)||!number(a.gain,b.gain_db)||!number(a.q,b.q)||!number(a.slope,b.slope)||!number(a.preamp,s.preamp_db)){
        SetWindowTextW(a.status,L"Invalid number. Use decimal point; edits not applied.");return;
    }
    b.kind=static_cast<uint32_t>(k);b.enabled=SendMessageW(a.enabled,BM_GETCHECK,0,0)==BST_CHECKED;
    s.bypass=SendMessageW(a.bypass,BM_GETCHECK,0,0)==BST_CHECKED;
    if(!a.model.edit(s)){SetWindowTextW(a.status,L"Out of range: Hz 20-20000 | gain +/-12 | Q .25-10 | slope .1-1 | preamp -24..0");return;}
    refresh(hwnd,a);SetWindowTextW(a.status,L"Preview updated | Audio output remains disconnected");
}
LRESULT CALLBACK proc(HWND hwnd,UINT msg,WPARAM wp,LPARAM lp){
    if(msg==WM_NCCREATE){auto c=reinterpret_cast<CREATESTRUCTW*>(lp);SetWindowLongPtrW(hwnd,GWLP_USERDATA,reinterpret_cast<LONG_PTR>(c->lpCreateParams));}
    auto* a=reinterpret_cast<App*>(GetWindowLongPtrW(hwnd,GWLP_USERDATA));
    if(!a)return DefWindowProcW(hwnd,msg,wp,lp);
    switch(msg){
    case WM_CREATE:return create(hwnd,*a)?0:-1;
    case WM_GETMINMAXINFO:{auto* m=reinterpret_cast<MINMAXINFO*>(lp);m->ptMinTrackSize={940,680};return 0;}
    case WM_SIZE:if(a->status)layout(hwnd,*a);InvalidateRect(hwnd,nullptr,TRUE);return 0;
    case WM_ERASEBKGND:{RECT r{};GetClientRect(hwnd,&r);FillRect(reinterpret_cast<HDC>(wp),&r,a->background);return 1;}
    case WM_CTLCOLORSTATIC:{auto dc=reinterpret_cast<HDC>(wp);SetTextColor(dc,fg);SetBkMode(dc,TRANSPARENT);return reinterpret_cast<LRESULT>(a->background);}
    case WM_PAINT:paint(hwnd,*a);return 0;
    case WM_COMMAND:{
        const auto id=LOWORD(wp),event=HIWORD(wp);
        if(id==list_id&&event==LBN_SELCHANGE){
            const auto n=SendMessageW(a->list,LB_GETCURSEL,0,0);if(n>=0&&n<a->model.draft().count){a->selected=static_cast<unsigned>(n);fields(*a);InvalidateRect(hwnd,nullptr,TRUE);SetWindowTextW(a->status,L"Band selected | Apply field edits before switching bands");}
        }else if((id==count_id&&event==CBN_SELCHANGE)||(id==flat_id&&event==BN_CLICKED)){
            const auto index=SendMessageW(a->count,CB_GETCURSEL,0,0);
            if(index>=0&&index<8&&MessageBoxW(hwnd,L"Replace all bands with a flat layout? Unapplied field edits will be discarded.",L"LJ-EQ Studio",MB_YESNO|MB_ICONQUESTION|MB_DEFBUTTON2)==IDYES){
                a->model.new_flat_layout(static_cast<unsigned>(index)+5);a->selected=0;refresh(hwnd,*a);SetWindowTextW(a->status,L"Flat bands created | Preamp and bypass retained");
            }else SendMessageW(a->count,CB_SETCURSEL,a->model.draft().count-5,0);
        }else if(id==apply_id&&event==BN_CLICKED)apply(hwnd,*a);
        return 0;
    }
    case WM_DESTROY:PostQuitMessage(0);return 0;
    case WM_NCDESTROY:SetWindowLongPtrW(hwnd,GWLP_USERDATA,0);break;
    }
    return DefWindowProcW(hwnd,msg,wp,lp);
}
}
int WINAPI wWinMain(HINSTANCE instance,HINSTANCE,LPWSTR,int show){
    App app;WNDCLASSW wc{};wc.lpfnWndProc=proc;wc.hInstance=instance;wc.lpszClassName=L"LJEQEditorPreview";wc.hCursor=LoadCursorW(nullptr,IDC_ARROW);
    if(!RegisterClassW(&wc))return 1;
    HWND hwnd=CreateWindowExW(WS_EX_CONTROLPARENT,wc.lpszClassName,L"LJ-EQ Studio - Native Preview",WS_OVERLAPPEDWINDOW|WS_CLIPCHILDREN,CW_USEDEFAULT,CW_USEDEFAULT,1100,760,nullptr,nullptr,instance,&app);
    if(!hwnd)return 2;
    ShowWindow(hwnd,show);UpdateWindow(hwnd);MSG msg{};BOOL result;
    while((result=GetMessageW(&msg,nullptr,0,0))>0){if(!IsDialogMessageW(hwnd,&msg)){TranslateMessage(&msg);DispatchMessageW(&msg);}}
    return result<0?3:static_cast<int>(msg.wParam);
}
