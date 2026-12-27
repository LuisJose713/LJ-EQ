#pragma once
#include <windows.h>
#include <d2d1.h>
#include <dwrite.h>
#include <wrl/client.h>
#include <array>
#include <algorithm>
#include <cwchar>
#include <span>

// UI-thread-only DC interop renderer. Native child controls remain Win32.
// D2D rasterizes at the physical size of the target; no GPU guarantee.
namespace studio_ui {
using Microsoft::WRL::ComPtr;
// One UI-thread backbuffer, reused until the physical client size changes.
// Avoid allocating a full UHD bitmap on every spectrum or meter repaint.
class BackBuffer {
    HDC dc=nullptr;
    HBITMAP bitmap=nullptr;
    HGDIOBJ previous=nullptr;
    int width=0,height=0;
    void reset() noexcept {
        if(dc&&previous)SelectObject(dc,previous);
        if(bitmap)DeleteObject(bitmap);
        if(dc)DeleteDC(dc);
        dc=nullptr;bitmap=nullptr;previous=nullptr;width=height=0;
    }
public:
    BackBuffer()=default;
    BackBuffer(const BackBuffer&)=delete;
    BackBuffer& operator=(const BackBuffer&)=delete;
    ~BackBuffer(){reset();}
    void release() noexcept {reset();}
    // Small control surfaces share a grow-only bitmap. Never use this for the
    // main window, where shrinking should also release a large backing store.
    HDC acquire_at_least(HDC reference,int w,int h) noexcept {
        if(!reference||w<=0||h<=0)return nullptr;
        if(dc&&w<=width&&h<=height)return dc;
        return acquire(reference,(std::max)(w,width),(std::max)(h,height));
    }
    // Allow modest slack while dragging. Do not retain a large backing
    // store after shrinking or combine peak dimensions from different frames.
    HDC acquire_window(HDC reference,int w,int h,bool resizing) noexcept {
        if(!resizing||w<=0||h<=0||w>32768||h>32768)return acquire(reference,w,h);
        if(dc&&width>=w&&height>=h&&width-w<256&&height-h<192)return dc;
        const int bw=(w+127)/128*128,bh=(h+63)/64*64;
        if(auto expanded=acquire(reference,bw,bh))return expanded;
        return acquire(reference,w,h);
    }
    // Bind Direct2D to the same allocation across adjacent resize steps.
    // Only the visible client rectangle is copied to the paint DC.
    RECT bounds() const noexcept {return {0,0,width,height};}
    HDC acquire(HDC reference,int w,int h) noexcept {
        // Cap a single buffer at roughly 128 MiB for extreme virtual displays.
        if(!reference||w<=0||h<=0||static_cast<unsigned long long>(w)*h>33554432ull)return nullptr;
        if(dc&&w==width&&h==height)return dc;
        reset();
        dc=CreateCompatibleDC(reference);
        if(!dc)return nullptr;
        bitmap=CreateCompatibleBitmap(reference,w,h);
        if(!bitmap){reset();return nullptr;}
        auto selected=SelectObject(dc,bitmap);
        if(!selected||selected==HGDI_ERROR){reset();return nullptr;}
        previous=selected;width=w;height=h;return dc;
    }
};
class Canvas {
    ComPtr<ID2D1Factory> factory;
    ComPtr<IDWriteFactory> writer;
    ComPtr<ID2D1DCRenderTarget> target;
    ComPtr<ID2D1SolidColorBrush> brush;
    ComPtr<ID2D1LinearGradientBrush> spectrum_brush,dial_brush;
    ID2D1LinearGradientBrush* vertical(ComPtr<ID2D1LinearGradientBrush>& cached,
                                      float top,float bottom,D2D1_COLOR_F hi,D2D1_COLOR_F lo){
        const auto start=D2D1::Point2F(0,top),end=D2D1::Point2F(0,bottom);
        if(!cached){
            D2D1_GRADIENT_STOP stops[]={{0.f,hi},{1.f,lo}};
            ComPtr<ID2D1GradientStopCollection> colors;
            if(FAILED(target->CreateGradientStopCollection(stops,2,colors.GetAddressOf()))||
               FAILED(target->CreateLinearGradientBrush(D2D1::LinearGradientBrushProperties(start,end),
                                                        colors.Get(),cached.GetAddressOf())))return nullptr;
        }else{cached->SetStartPoint(start);cached->SetEndPoint(end);}
        return cached.Get();
    }
    std::array<ComPtr<IDWriteTextFormat>,4> formats;
    std::array<ComPtr<IDWriteInlineObject>,4> ellipses;
    ComPtr<IDWriteTextFormat> menu_format;
    ComPtr<IDWriteTypography> numeric_typography;
    ComPtr<ID2D1StrokeStyle> menu_stroke;
    bool active=false;
    bool initialize_menu_format(){
        if(!writer&&FAILED(DWriteCreateFactory(DWRITE_FACTORY_TYPE_SHARED,__uuidof(IDWriteFactory),reinterpret_cast<IUnknown**>(writer.ReleaseAndGetAddressOf()))))return false;
        if(!menu_format){
            if(FAILED(writer->CreateTextFormat(L"Segoe UI",nullptr,DWRITE_FONT_WEIGHT_NORMAL,DWRITE_FONT_STYLE_NORMAL,DWRITE_FONT_STRETCH_NORMAL,13.5f,L"es-CO",menu_format.ReleaseAndGetAddressOf())))return false;
            menu_format->SetWordWrapping(DWRITE_WORD_WRAPPING_NO_WRAP);
        }
        return true;
    }
    static D2D1_COLOR_F rgba(COLORREF c,float a=1.f) noexcept {
        return D2D1::ColorF(GetRValue(c)/255.f,GetGValue(c)/255.f,GetBValue(c)/255.f,a);
    }
    bool initialize(){
        if(!factory&&FAILED(D2D1CreateFactory(D2D1_FACTORY_TYPE_SINGLE_THREADED,factory.ReleaseAndGetAddressOf())))return false;
        if(!writer&&FAILED(DWriteCreateFactory(DWRITE_FACTORY_TYPE_SHARED,__uuidof(IDWriteFactory),reinterpret_cast<IUnknown**>(writer.ReleaseAndGetAddressOf()))))return false;
        constexpr float sizes[]={12.f,14.f,19.f,26.f};
        for(unsigned i=0;i<formats.size();++i){
            if(formats[i])continue;
            if(FAILED(writer->CreateTextFormat(L"Segoe UI",nullptr,i>=2?DWRITE_FONT_WEIGHT_SEMI_BOLD:DWRITE_FONT_WEIGHT_NORMAL,DWRITE_FONT_STYLE_NORMAL,DWRITE_FONT_STRETCH_NORMAL,sizes[i],L"es-CO",formats[i].ReleaseAndGetAddressOf())))return false;
            formats[i]->SetWordWrapping(DWRITE_WORD_WRAPPING_NO_WRAP);
            // Narrow cards and translated labels remain legible instead of
            // cutting a glyph in half. The native control retains its full name.
            DWRITE_TRIMMING trim{DWRITE_TRIMMING_GRANULARITY_CHARACTER,0,0};
            if(SUCCEEDED(writer->CreateEllipsisTrimmingSign(formats[i].Get(),ellipses[i].ReleaseAndGetAddressOf())))
                formats[i]->SetTrimming(&trim,ellipses[i].Get());
        }
        if(!target){
            const auto props=D2D1::RenderTargetProperties(D2D1_RENDER_TARGET_TYPE_DEFAULT,D2D1::PixelFormat(DXGI_FORMAT_B8G8R8A8_UNORM,D2D1_ALPHA_MODE_IGNORE),96.f,96.f);
            if(FAILED(factory->CreateDCRenderTarget(&props,target.ReleaseAndGetAddressOf())))return false;
        }
        if(!brush&&FAILED(target->CreateSolidColorBrush(D2D1::ColorF(D2D1::ColorF::White),brush.ReleaseAndGetAddressOf())))return false;
        return true;
    }
    ID2D1SolidColorBrush* color(COLORREF c,float a=1.f){brush->SetColor(rgba(c,a));return brush.Get();}
    static D2D1_RECT_F rect(float x,float y,float w,float h){return D2D1::RectF(x,y,x+w,y+h);}
public:
    enum Text { caption, body, value, title };
    // UI thread only; release the size-dependent Direct2D surface and
    // dependent brush when the window is hidden. Keep font/layout metadata.
    // Never destroy an active drawing session. begin() recreates lazily.
    void release_surface() noexcept {
        if(active)return;
        spectrum_brush.Reset();dial_brush.Reset();brush.Reset();target.Reset();
    }
    bool begin(HDC dc,const RECT& pixels,unsigned dpi){
        if(active||pixels.right<=pixels.left||pixels.bottom<=pixels.top||!initialize())return false;
        if(FAILED(target->BindDC(dc,&pixels)))return false;
        const float d=static_cast<float>(dpi?dpi:96);target->SetDpi(d,d);target->SetTransform(D2D1::Matrix3x2F::Identity());
        target->SetAntialiasMode(D2D1_ANTIALIAS_MODE_PER_PRIMITIVE);target->SetTextAntialiasMode(D2D1_TEXT_ANTIALIAS_MODE_GRAYSCALE);
        target->BeginDraw();active=true;return true;
    }
    bool end(){
        if(!active)return false;active=false;
        if(FAILED(target->EndDraw())){spectrum_brush.Reset();dial_brush.Reset();brush.Reset();target.Reset();return false;}return true;
    }
    void clear(COLORREF c){target->Clear(rgba(c));}
    // Menu-only typography. Measurement and painting share the same DirectWrite
    // font, natural glyph metrics and per-monitor DIP coordinate space.
    bool menu_measure(const wchar_t* str,UINT32 count,float& width){
        if(!initialize_menu_format())return false;
        ComPtr<IDWriteTextLayout> layout;
        if(FAILED(writer->CreateTextLayout(str,count,menu_format.Get(),8192.f,100.f,layout.GetAddressOf())))return false;
        DWRITE_TEXT_METRICS metrics{};
        if(FAILED(layout->GetMetrics(&metrics)))return false;
        width=metrics.widthIncludingTrailingWhitespace;return true;
    }
    bool menu_text(const wchar_t* str,UINT32 count,float x,float y,float w,float h,COLORREF c,bool right=false,UINT32 underline=UINT32(-1)){
        if(!active||w<=0||h<=0||!initialize_menu_format())return false;
        if(!count)return true;
        ComPtr<IDWriteTextLayout> layout;
        if(FAILED(writer->CreateTextLayout(str,count,menu_format.Get(),w,h,layout.GetAddressOf())))return false;
        layout->SetTextAlignment(right?DWRITE_TEXT_ALIGNMENT_TRAILING:DWRITE_TEXT_ALIGNMENT_LEADING);
        layout->SetParagraphAlignment(DWRITE_PARAGRAPH_ALIGNMENT_CENTER);
        if(underline<count)layout->SetUnderline(TRUE,DWRITE_TEXT_RANGE{underline,1});
        target->DrawTextLayout(D2D1::Point2F(x,y),layout.Get(),color(c),D2D1_DRAW_TEXT_OPTIONS_CLIP);
        return true;
    }
    void menu_fill(float x,float y,float w,float h,COLORREF c,float radius){
        if(w>0&&h>0)target->FillRoundedRectangle(D2D1::RoundedRect(rect(x,y,w,h),radius,radius),color(c));
    }
    void box(float x,float y,float w,float h,COLORREF c){if(w>0&&h>0)target->FillRectangle(rect(x,y,w,h),color(c));}
    void surface(float x,float y,float w,float h,COLORREF fill,COLORREF edge,float radius=10.f){
        if(w<=1||h<=1)return;
        const auto r=D2D1::RoundedRect(rect(x+.5f,y+.5f,w-1,h-1),radius,radius);
        target->FillRoundedRectangle(r,color(fill));target->DrawRoundedRectangle(r,color(edge),1.f);
    }
    void line(float x,float y,float xx,float yy,COLORREF c,float width=1.f){target->DrawLine(D2D1::Point2F(x,y),D2D1::Point2F(xx,yy),color(c),width);}
    void circle(float x,float y,float radius,COLORREF fill,COLORREF edge,float width){
        const auto e=D2D1::Ellipse(D2D1::Point2F(x,y),radius,radius);target->FillEllipse(e,color(fill));target->DrawEllipse(e,color(edge),width);
    }
    void dial_face(float x,float y,float radius,COLORREF fallback){
        if(radius<=0)return;
        const auto e=D2D1::Ellipse(D2D1::Point2F(x,y),radius,radius);
        auto metal=vertical(dial_brush,y-radius,y+radius,rgba(RGB(68,84,109)),rgba(RGB(23,32,50)));
        if(metal)target->FillEllipse(e,metal);
        else target->FillEllipse(e,color(fallback));
    }
    void label(const wchar_t* str,float x,float y,float w,float h,COLORREF c,Text font=body,bool center=false){
        if(w<=0||h<=0)return;
        auto* f=formats[font].Get();f->SetTextAlignment(center?DWRITE_TEXT_ALIGNMENT_CENTER:DWRITE_TEXT_ALIGNMENT_LEADING);
        f->SetParagraphAlignment(DWRITE_PARAGRAPH_ALIGNMENT_CENTER);
        target->DrawText(str,static_cast<UINT32>(std::wcslen(str)),f,rect(x,y,w,h),color(c),D2D1_DRAW_TEXT_OPTIONS_CLIP);
    }
    // Tabular figures prevent readouts from shifting when audio levels change.
    void instrument_number(const wchar_t* str,float x,float y,float w,float h,COLORREF c){
        if(!active||w<=0||h<=0)return;
        auto* format=formats[value].Get();
        const auto count=static_cast<UINT32>(std::wcslen(str));
        if(!count)return;
        ComPtr<IDWriteTextLayout> layout;
        if(FAILED(writer->CreateTextLayout(str,count,format,w,h,layout.GetAddressOf()))){label(str,x,y,w,h,c,value,true);return;}
        layout->SetTextAlignment(DWRITE_TEXT_ALIGNMENT_CENTER);
        layout->SetParagraphAlignment(DWRITE_PARAGRAPH_ALIGNMENT_CENTER);
        if(!numeric_typography&&SUCCEEDED(writer->CreateTypography(numeric_typography.ReleaseAndGetAddressOf()))){
            if(FAILED(numeric_typography->AddFontFeature(DWRITE_FONT_FEATURE{DWRITE_FONT_FEATURE_TAG_TABULAR_FIGURES,1})))numeric_typography.Reset();
        }
        if(numeric_typography)layout->SetTypography(numeric_typography.Get(),DWRITE_TEXT_RANGE{0,count});
        target->DrawTextLayout(D2D1::Point2F(x,y),layout.Get(),color(c),D2D1_DRAW_TEXT_OPTIONS_CLIP);
    }
    void path(std::span<const D2D1_POINT_2F> points,COLORREF c,bool fill,float width=2.f,float alpha=1.f,float fade_top=0,float fade_bottom=0){
        if(points.size()<2)return;
        ComPtr<ID2D1PathGeometry> shape;ComPtr<ID2D1GeometrySink> sink;
        if(FAILED(factory->CreatePathGeometry(shape.GetAddressOf()))||FAILED(shape->Open(sink.GetAddressOf())))return;
        sink->BeginFigure(points.front(),fill?D2D1_FIGURE_BEGIN_FILLED:D2D1_FIGURE_BEGIN_HOLLOW);
        sink->AddLines(points.data()+1,static_cast<UINT32>(points.size()-1));sink->EndFigure(fill?D2D1_FIGURE_END_CLOSED:D2D1_FIGURE_END_OPEN);
        if(FAILED(sink->Close()))return;
        if(fill&&fade_bottom>fade_top){
            if(auto fade=vertical(spectrum_brush,fade_top,fade_bottom,rgba(c,alpha),rgba(c,.015f))){
                target->FillGeometry(shape.Get(),fade);return;
            }
        }
        if(fill)target->FillGeometry(shape.Get(),color(c,alpha));else target->DrawGeometry(shape.Get(),color(c,alpha),width);
    }
    // Menu glyphs use rounded caps and joins to stay clean at small DPI sizes.
    void menu_path(std::span<const D2D1_POINT_2F> points,COLORREF c,float width){
        if(!active||points.size()<2)return;
        if(!menu_stroke){
            const auto props=D2D1::StrokeStyleProperties(D2D1_CAP_STYLE_ROUND,D2D1_CAP_STYLE_ROUND,D2D1_CAP_STYLE_ROUND,D2D1_LINE_JOIN_ROUND,2.f,D2D1_DASH_STYLE_SOLID,0.f);
            if(FAILED(factory->CreateStrokeStyle(&props,nullptr,0,menu_stroke.ReleaseAndGetAddressOf()))){path(points,c,false,width);return;}
        }
        ComPtr<ID2D1PathGeometry> shape;ComPtr<ID2D1GeometrySink> sink;
        if(FAILED(factory->CreatePathGeometry(shape.GetAddressOf()))||FAILED(shape->Open(sink.GetAddressOf())))return;
        sink->BeginFigure(points.front(),D2D1_FIGURE_BEGIN_HOLLOW);
        sink->AddLines(points.data()+1,static_cast<UINT32>(points.size()-1));
        sink->EndFigure(D2D1_FIGURE_END_OPEN);
        if(SUCCEEDED(sink->Close()))target->DrawGeometry(shape.Get(),color(c),width,menu_stroke.Get());
    }
    void push_clip(float x,float y,float w,float h){target->PushAxisAlignedClip(rect(x,y,w,h),D2D1_ANTIALIAS_MODE_PER_PRIMITIVE);}
    void pop_clip(){target->PopAxisAlignedClip();}
};
}
