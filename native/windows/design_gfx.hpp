#pragma once
#include <windows.h>
#include <d2d1.h>
#include <d2d1helper.h>
#include <dwrite.h>
#include <dwrite_1.h>
#include <wrl/client.h>
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cwchar>
#include <initializer_list>
#include <map>
#include <string>
#include <vector>
#include <ljeq/design_layout.hpp>
#include "studio_theme.hpp"
#include "design_fonts.hpp"

// Drawing in design units with Direct2D and DirectWrite, plus the software
// painter for the static backdrop (radial light, panels and their shadows).
// Everything is vector or computed at the physical resolution of the window.
namespace studio_ui::gfx {
using Microsoft::WRL::ComPtr;
using ljeq::design::Rect;

// ---- Device-independent bitmap with a memory DC ----------------------------
class Dib {
    HDC dc_=nullptr;
    HBITMAP bitmap_=nullptr;
    HGDIOBJ previous_=nullptr;
    std::uint32_t* bits_=nullptr;
    int width_=0,height_=0;
public:
    Dib()=default;
    Dib(const Dib&)=delete;
    Dib& operator=(const Dib&)=delete;
    ~Dib(){reset();}
    void reset()noexcept{
        if(dc_&&previous_)SelectObject(dc_,previous_);
        if(bitmap_)DeleteObject(bitmap_);
        if(dc_)DeleteDC(dc_);
        dc_=nullptr;bitmap_=nullptr;previous_=nullptr;bits_=nullptr;width_=height_=0;
    }
    // Top-down 32-bit BGRA. Returns false for sizes beyond ~16K x 8K.
    bool ensure(int w,int h)noexcept{
        if(dc_&&w==width_&&h==height_)return true;
        reset();
        if(w<=0||h<=0||static_cast<unsigned long long>(w)*static_cast<unsigned long long>(h)>134217728ull)return false;
        BITMAPINFO info{};info.bmiHeader.biSize=sizeof(info.bmiHeader);
        info.bmiHeader.biWidth=w;info.bmiHeader.biHeight=-h;info.bmiHeader.biPlanes=1;
        info.bmiHeader.biBitCount=32;info.bmiHeader.biCompression=BI_RGB;
        void* memory=nullptr;
        dc_=CreateCompatibleDC(nullptr);
        if(!dc_)return false;
        bitmap_=CreateDIBSection(dc_,&info,DIB_RGB_COLORS,&memory,nullptr,0);
        if(!bitmap_){reset();return false;}
        previous_=SelectObject(dc_,bitmap_);
        bits_=static_cast<std::uint32_t*>(memory);width_=w;height_=h;
        return true;
    }
    HDC dc()const noexcept{return dc_;}
    std::uint32_t* bits()const noexcept{return bits_;}
    int width()const noexcept{return width_;}
    int height()const noexcept{return height_;}
    bool valid()const noexcept{return bits_!=nullptr;}
};

// ---- Software painter for the backdrop --------------------------------------
struct Raster {
    std::uint32_t* bits;int width,height;double scale;
    static std::uint32_t pack(float r,float g,float b)noexcept{
        const auto v=[](float f){return static_cast<std::uint32_t>(std::clamp(f,0.f,255.f));};
        return 0xFF000000u|(v(r)<<16)|(v(g)<<8)|v(b);
    }
    void blend(int x,int y,const Rgba& c,float a)noexcept{
        if(x<0||y<0||x>=width||y>=height||a<=0.f)return;
        auto& p=bits[static_cast<size_t>(y)*width+x];
        const float r=float((p>>16)&255),g=float((p>>8)&255),b=float(p&255);
        a=std::min(a,1.f);
        p=pack(r+(c.r*255.f-r)*a+.5f,g+(c.g*255.f-g)*a+.5f,b+(c.b*255.f-b)*a+.5f);
    }
    // CSS radial-gradient(rx ry at cx cy, a 0%, b 55%, c 100%), dithered.
    void radial_background(const DesignTheme& t)noexcept{
        const double rx=1.2*width,ry=.9*height,cx=t.bg_x*width,cy=t.bg_y*height;
        std::vector<Rgba> ramp(1025);
        for(int i=0;i<=1024;++i){
            const float at=float(i)/1024.f;
            ramp[i]=at<.55f?lerp(t.bg0,t.bg1,at/.55f):lerp(t.bg1,t.bg2,(at-.55f)/.45f);
        }
        static constexpr float bayer[4][4]={{0,8,2,10},{12,4,14,6},{3,11,1,9},{15,7,13,5}};
        std::vector<float> dx2(width);
        for(int x=0;x<width;++x){const float d=float((x+.5-cx)/rx);dx2[x]=d*d;}
        for(int y=0;y<height;++y){
            const float dy=float((y+.5-cy)/ry),dy2=dy*dy;
            auto* row=bits+static_cast<size_t>(y)*width;
            for(int x=0;x<width;++x){
                const float at=std::min(1.f,std::sqrt(dx2[x]+dy2));
                const auto& c=ramp[static_cast<int>(at*1024.f)];
                const float n=(bayer[y&3][x&3]+.5f)/16.f;
                row[x]=pack(c.r*255.f+n,c.g*255.f+n,c.b*255.f+n);
            }
        }
    }
    static float rounded_distance(float px,float py,float cx,float cy,float hw,float hh,float radius)noexcept{
        const float qx=std::abs(px-cx)-(hw-radius),qy=std::abs(py-cy)-(hh-radius);
        const float ax=std::max(qx,0.f),ay=std::max(qy,0.f);
        return std::sqrt(ax*ax+ay*ay)+std::min(std::max(qx,qy),0.f)-radius;
    }
    struct Box {float cx,cy,hw,hh,r;int x0,y0,x1,y1;};
    // Last column whose centre lies left of `limit`, never behind `x`: the
    // caller's loop then continues past the skipped run.
    static int skip_to(int x,float limit)noexcept{
        return std::max(x,static_cast<int>(std::ceil(limit-.5f))-1);
    }
    Box device(const Rect& r,double radius,double grow=0)const noexcept{
        const float x=float(r.x*scale),y=float(r.y*scale),w=float(r.w*scale),h=float(r.h*scale);
        const float g=float(grow*scale);
        Box b{x+w/2,y+h/2,w/2,h/2,std::min(float(radius*scale),std::min(w,h)/2),0,0,0,0};
        b.x0=std::max(0,int(std::floor(x-g))-1);b.y0=std::max(0,int(std::floor(y-g))-1);
        b.x1=std::min(width,int(std::ceil(x+w+g))+1);b.y1=std::min(height,int(std::ceil(y+h+g))+1);
        return b;
    }
    // Vertical gradient (top to bottom of the rectangle), antialiased edge.
    void round_rect(const Rect& r,double radius,const Rgba& top,const Rgba& bottom)noexcept{
        if(r.empty())return;
        const auto b=device(r,radius);
        const float from=float(r.y*scale),span=std::max(1.f,float(r.h*scale));
        for(int y=b.y0;y<b.y1;++y){
            const float py=y+.5f;
            const auto c=lerp(top,bottom,std::clamp((py-from)/span,0.f,1.f));
            const bool middle=py>b.cy-b.hh+b.r&&py<b.cy+b.hh-b.r;
            for(int x=b.x0;x<b.x1;++x){
                const float px=x+.5f;
                float cover=1.f;
                if(!(middle&&px>b.cx-b.hw+1.f&&px<b.cx+b.hw-1.f))
                    cover=std::clamp(.5f-rounded_distance(px,py,b.cx,b.cy,b.hw,b.hh,b.r),0.f,1.f);
                if(cover>0)blend(x,y,c,c.a*cover);
            }
        }
    }
    void round_rect(const Rect& r,double radius,const Rgba& fill)noexcept{round_rect(r,radius,fill,fill);}
    // CSS border: `width` design units inside the rectangle.
    void border(const Rect& r,double radius,const Rgba& color,double thickness=1.)noexcept{
        if(r.empty())return;
        const auto b=device(r,radius);
        const float t=std::max(1.f,float(std::floor(thickness*scale+.25)));
        for(int y=b.y0;y<b.y1;++y)for(int x=b.x0;x<b.x1;++x){
            const float px=x+.5f,py=y+.5f;
            if(px>b.cx-b.hw+t+b.r&&px<b.cx+b.hw-t-b.r&&py>b.cy-b.hh+t+1&&py<b.cy+b.hh-t-1){x=skip_to(x,b.cx+b.hw-t-b.r);continue;}
            const float d=rounded_distance(px,py,b.cx,b.cy,b.hw,b.hh,b.r);
            const float cover=std::clamp(.5f-d,0.f,1.f)-std::clamp(.5f-(d+t),0.f,1.f);
            if(cover>0)blend(x,y,color,color.a*cover);
        }
    }
    // CSS box-shadow: offset down by dy, gaussian blur radius `blur`,
    // drawn only outside the casting rectangle.
    void shadow(const Rect& r,double radius,double dy,double blur,const Rgba& color)noexcept{
        if(r.empty()||color.a<=0)return;
        const double sigma=blur/2.;
        const auto cast=device(r.offset(0,dy),radius,sigma*3);
        const auto own=device(r,radius);
        const float s=std::max(.5f,float(sigma*scale)),k=1.f/(s*1.41421356f);
        std::vector<float> falloff(1024);
        for(int i=0;i<1024;++i){const float d=(i/1023.f*6.f-3.f)*s;falloff[i]=.5f*std::erfc(d*k);}
        for(int y=cast.y0;y<cast.y1;++y)for(int x=cast.x0;x<cast.x1;++x){
            const float px=x+.5f,py=y+.5f;
            if(py>own.cy-own.hh+own.r+1&&py<own.cy+own.hh-own.r-1&&px>own.cx-own.hw+1&&px<own.cx+own.hw-1){x=skip_to(x,own.cx+own.hw-1);continue;}
            const float inside=rounded_distance(px,py,own.cx,own.cy,own.hw,own.hh,own.r);
            const float outside=std::clamp(.5f+inside,0.f,1.f);
            if(outside<=0)continue;
            const float d=rounded_distance(px,py,cast.cx,cast.cy,cast.hw,cast.hh,cast.r);
            const float at=(d/s+3.f)/6.f;
            const float a=at<=0?1.f:at>=1?0.f:falloff[static_cast<int>(at*1023.f)];
            if(a>0.002f)blend(x,y,color,color.a*a*outside);
        }
    }
};

// ---- Fonts and text ----------------------------------------------------------
enum class Face:unsigned{sans,sans_thin,sans_semi,sans_bold,mono,mono_bold};
struct Font {
    Face face=Face::sans;
    float size=12;
    float tracking=0; // design units added after each character
};
enum class Align{left,center,right};

struct Stop {float at;Rgba color;};

// ---- Direct2D canvas in design units ------------------------------------------
class Gfx {
    ComPtr<ID2D1Factory> factory_;
    ComPtr<IDWriteFactory> writer_;
    ComPtr<ID2D1DCRenderTarget> rt_;
    ComPtr<ID2D1SolidColorBrush> solid_;
    ComPtr<ID2D1StrokeStyle> round_stroke_,dash_stroke_;
    std::map<std::pair<unsigned,int>,ComPtr<IDWriteTextFormat>> formats_;
    std::map<std::string,ComPtr<ID2D1PathGeometry>> paths_;
    ComPtr<ID2D1Bitmap> backdrop_;
    std::uint64_t backdrop_key_=0;
    unsigned backdrop_w_=0,backdrop_h_=0;
    IDWriteFontCollection* fonts_=nullptr;
    bool active_=false;
    double scale_=1;

    static D2D1_COLOR_F d2d(const Rgba& c)noexcept{return D2D1::ColorF(c.r,c.g,c.b,c.a);}
    static D2D1_RECT_F d2d(const Rect& r)noexcept{
        return D2D1::RectF(float(r.x),float(r.y),float(r.right()),float(r.bottom()));
    }
    ID2D1SolidColorBrush* ink(const Rgba& c){solid_->SetColor(d2d(c));return solid_.Get();}
    IDWriteTextFormat* format(const Font& f){
        const auto key=std::make_pair(unsigned(f.face),int(std::lround(f.size*8)));
        auto found=formats_.find(key);
        if(found!=formats_.end())return found->second.Get();
        const wchar_t* family=fonts::regular;
        DWRITE_FONT_WEIGHT weight=DWRITE_FONT_WEIGHT_NORMAL;
        // One typographic family; DirectWrite picks the file by its weight.
        if(f.face==Face::sans_thin)weight=DWRITE_FONT_WEIGHT_EXTRA_LIGHT;
        else if(f.face==Face::sans_semi)weight=DWRITE_FONT_WEIGHT_SEMI_BOLD;
        else if(f.face==Face::sans_bold)weight=DWRITE_FONT_WEIGHT_BOLD;
        const bool fixed=f.face==Face::mono||f.face==Face::mono_bold;
        if(fixed)family=fonts::mono;
        if(f.face==Face::mono_bold)weight=DWRITE_FONT_WEIGHT_SEMI_BOLD;
        if(!fonts_)family=fixed?L"Consolas":L"Segoe UI";
        ComPtr<IDWriteTextFormat> made;
        if(FAILED(writer_->CreateTextFormat(family,fonts_,weight,DWRITE_FONT_STYLE_NORMAL,DWRITE_FONT_STRETCH_NORMAL,f.size,L"es-CO",made.GetAddressOf())))return nullptr;
        made->SetWordWrapping(DWRITE_WORD_WRAPPING_NO_WRAP);
        auto* raw=made.Get();
        formats_.emplace(key,std::move(made));
        return raw;
    }
    ComPtr<IDWriteTextLayout> layout_of(const wchar_t* text,const Font& f,float width,float height){
        ComPtr<IDWriteTextLayout> layout;
        auto* fmt=format(f);
        const auto count=static_cast<UINT32>(std::wcslen(text));
        if(!fmt||FAILED(writer_->CreateTextLayout(text,count,fmt,width,height,layout.GetAddressOf())))return nullptr;
        if(f.tracking!=0){
            ComPtr<IDWriteTextLayout1> spaced;
            if(SUCCEEDED(layout.As(&spaced)))spaced->SetCharacterSpacing(0.f,f.tracking,0.f,DWRITE_TEXT_RANGE{0,count});
        }
        return layout;
    }
public:
    bool initialize(){
        if(!factory_&&FAILED(D2D1CreateFactory(D2D1_FACTORY_TYPE_SINGLE_THREADED,factory_.ReleaseAndGetAddressOf())))return false;
        if(!writer_&&FAILED(DWriteCreateFactory(DWRITE_FACTORY_TYPE_SHARED,__uuidof(IDWriteFactory),
            reinterpret_cast<IUnknown**>(writer_.ReleaseAndGetAddressOf()))))return false;
        fonts::register_gdi();
        fonts_=fonts::collection(writer_.Get());
        if(!rt_){
            const auto props=D2D1::RenderTargetProperties(D2D1_RENDER_TARGET_TYPE_DEFAULT,
                D2D1::PixelFormat(DXGI_FORMAT_B8G8R8A8_UNORM,D2D1_ALPHA_MODE_PREMULTIPLIED),96.f,96.f);
            if(FAILED(factory_->CreateDCRenderTarget(&props,rt_.ReleaseAndGetAddressOf())))return false;
        }
        if(!solid_&&FAILED(rt_->CreateSolidColorBrush(D2D1::ColorF(D2D1::ColorF::White),solid_.ReleaseAndGetAddressOf())))return false;
        if(!round_stroke_){
            const auto round=D2D1::StrokeStyleProperties(D2D1_CAP_STYLE_ROUND,D2D1_CAP_STYLE_ROUND,D2D1_CAP_STYLE_ROUND,
                D2D1_LINE_JOIN_ROUND,2.f,D2D1_DASH_STYLE_SOLID,0.f);
            factory_->CreateStrokeStyle(&round,nullptr,0,round_stroke_.ReleaseAndGetAddressOf());
        }
        return true;
    }
    void release_device()noexcept{
        if(active_)return;
        solid_.Reset();backdrop_.Reset();rt_.Reset();
    }
    // `pixels` selects the part of the DC to paint; the canvas is design
    // units of the whole window, so only the offset changes.
    bool begin(HDC dc,const RECT& pixels,double scale){
        if(active_||pixels.right<=pixels.left||pixels.bottom<=pixels.top||!initialize())return false;
        if(FAILED(rt_->BindDC(dc,&pixels)))return false;
        scale_=scale;
        const float dpi=static_cast<float>(96.*scale);
        rt_->SetDpi(dpi,dpi);
        rt_->SetTransform(D2D1::Matrix3x2F::Translation(float(-pixels.left/scale),float(-pixels.top/scale)));
        rt_->SetAntialiasMode(D2D1_ANTIALIAS_MODE_PER_PRIMITIVE);
        rt_->SetTextAntialiasMode(D2D1_TEXT_ANTIALIAS_MODE_GRAYSCALE);
        rt_->BeginDraw();active_=true;return true;
    }
    bool end(){
        if(!active_)return false;
        active_=false;
        if(FAILED(rt_->EndDraw())){solid_.Reset();backdrop_.Reset();rt_.Reset();return false;}
        return true;
    }
    double scale()const noexcept{return scale_;}
    bool active()const noexcept{return active_;}
    // Snap a design coordinate to the middle of a device pixel.
    float crisp(double v)const noexcept{return float((std::floor(v*scale_)+.5)/scale_);}
    float hairline()const noexcept{return float(std::max(1.,std::floor(scale_+.25))/scale_);}

    void fill(const Rect& r,const Rgba& c){if(active_&&!r.empty())rt_->FillRectangle(d2d(r),ink(c));}
    void fill_round(const Rect& r,double radius,const Rgba& c){
        if(!active_||r.empty())return;
        const float rr=float(std::min(radius,std::min(r.w,r.h)/2));
        rt_->FillRoundedRectangle(D2D1::RoundedRect(d2d(r),rr,rr),ink(c));
    }
    // Border inside the box, as CSS draws it.
    void border(const Rect& r,double radius,const Rgba& c,double width=1.){
        if(!active_||r.empty())return;
        const double w=std::max(double(hairline()),width);
        const auto in=r.inset(w/2);
        const float rr=float(std::max(0.,std::min(radius,std::min(r.w,r.h)/2)-w/2));
        rt_->DrawRoundedRectangle(D2D1::RoundedRect(d2d(in),rr,rr),ink(c),float(w));
    }
    void line(double x0,double y0,double x1,double y1,const Rgba& c,double width=1.){
        if(active_)rt_->DrawLine(D2D1::Point2F(float(x0),float(y0)),D2D1::Point2F(float(x1),float(y1)),ink(c),float(width),round_stroke_.Get());
    }
    // Hairline grid: aligned to device pixels.
    void vline(double x,double y0,double y1,const Rgba& c){
        if(active_){const float at=crisp(x);rt_->DrawLine(D2D1::Point2F(at,float(y0)),D2D1::Point2F(at,float(y1)),ink(c),hairline());}
    }
    void hline(double x0,double x1,double y,const Rgba& c){
        if(active_){const float at=crisp(y);rt_->DrawLine(D2D1::Point2F(float(x0),at),D2D1::Point2F(float(x1),at),ink(c),hairline());}
    }
    void circle(double x,double y,double radius,const Rgba& c){
        if(active_&&radius>0)rt_->FillEllipse(D2D1::Ellipse(D2D1::Point2F(float(x),float(y)),float(radius),float(radius)),ink(c));
    }
    void ring(double x,double y,double radius,const Rgba& c,double width){
        if(active_&&radius>0)rt_->DrawEllipse(D2D1::Ellipse(D2D1::Point2F(float(x),float(y)),float(radius),float(radius)),ink(c),float(width));
    }
    ComPtr<ID2D1GradientStopCollection> stops(std::initializer_list<Stop> list){
        std::vector<D2D1_GRADIENT_STOP> raw;raw.reserve(list.size());
        for(const auto& s:list)raw.push_back({s.at,d2d(s.color)});
        ComPtr<ID2D1GradientStopCollection> out;
        if(raw.empty()||FAILED(rt_->CreateGradientStopCollection(raw.data(),UINT32(raw.size()),out.GetAddressOf())))out.Reset();
        return out;
    }
    ComPtr<ID2D1LinearGradientBrush> linear(double x0,double y0,double x1,double y1,std::initializer_list<Stop> list){
        ComPtr<ID2D1LinearGradientBrush> out;
        const auto colors=stops(list);
        if(colors&&FAILED(rt_->CreateLinearGradientBrush(D2D1::LinearGradientBrushProperties(
            D2D1::Point2F(float(x0),float(y0)),D2D1::Point2F(float(x1),float(y1))),colors.Get(),out.GetAddressOf())))out.Reset();
        return out;
    }
    // Vertical gradient inside a rounded rectangle (CSS 180deg).
    void vertical(const Rect& r,double radius,std::initializer_list<Stop> list){
        if(!active_||r.empty())return;
        if(const auto b=linear(r.x,r.y,r.x,r.bottom(),list)){
            const float rr=float(std::min(radius,std::min(r.w,r.h)/2));
            rt_->FillRoundedRectangle(D2D1::RoundedRect(d2d(r),rr,rr),b.Get());
        }
    }
    // CSS 135deg gradient.
    void diagonal(const Rect& r,double radius,std::initializer_list<Stop> list){
        if(!active_||r.empty())return;
        const double half=(r.w+r.h)/4;
        if(const auto b=linear(r.cx()-half,r.cy()-half,r.cx()+half,r.cy()+half,list)){
            const float rr=float(std::min(radius,std::min(r.w,r.h)/2));
            rt_->FillRoundedRectangle(D2D1::RoundedRect(d2d(r),rr,rr),b.Get());
        }
    }
    // Radial gradient: centre, radius and focal offset.
    void radial(double cx,double cy,double rx,double ry,double dx,double dy,std::initializer_list<Stop> list,double clip_radius=0){
        if(!active_||rx<=0||ry<=0)return;
        const auto colors=stops(list);ComPtr<ID2D1RadialGradientBrush> b;
        if(!colors||FAILED(rt_->CreateRadialGradientBrush(D2D1::RadialGradientBrushProperties(
            D2D1::Point2F(float(cx),float(cy)),D2D1::Point2F(float(dx),float(dy)),float(rx),float(ry)),colors.Get(),b.GetAddressOf())))return;
        const float erx=float(clip_radius>0?clip_radius:rx),ery=float(clip_radius>0?clip_radius:ry);
        rt_->FillEllipse(D2D1::Ellipse(D2D1::Point2F(float(cx),float(cy)),erx,ery),b.Get());
    }
    // Circle filled with a radial gradient whose centre may be off the circle's.
    void disc(double x,double y,double radius,double gx,double gy,double gradient_radius,std::initializer_list<Stop> list){
        if(!active_||radius<=0||gradient_radius<=0)return;
        const auto colors=stops(list);ComPtr<ID2D1RadialGradientBrush> b;
        if(!colors||FAILED(rt_->CreateRadialGradientBrush(D2D1::RadialGradientBrushProperties(
            D2D1::Point2F(float(gx),float(gy)),D2D1::Point2F(0,0),float(gradient_radius),float(gradient_radius)),colors.Get(),b.GetAddressOf())))return;
        rt_->FillEllipse(D2D1::Ellipse(D2D1::Point2F(float(x),float(y)),float(radius),float(radius)),b.Get());
    }
    // Soft glow of a disc (CSS box-shadow 0 0 blur color), gaussian falloff.
    void glow(double x,double y,double radius,double blur,const Rgba& c){
        const double sigma=std::max(.5,blur/2.),outer=radius+sigma*2.2,inner=std::max(0.,radius-sigma*1.6);
        if(!active_||outer<=0||c.a<=0)return;
        // Stacked translucent discs follow the blurred-disc profile; each ring
        // only adds the alpha still missing at its radius.
        const int rings=std::clamp(int((outer-inner)*scale_/1.5),6,28);
        double built=0;
        for(int i=0;i<=rings;++i){
            const double d=outer-(outer-inner)*i/rings;
            const double wanted=c.a*.5*std::erfc((d-radius)/(sigma*1.41421356));
            if(wanted-built<.002)continue;
            const double step=(wanted-built)/std::max(1e-3,1.-built);
            rt_->FillEllipse(D2D1::Ellipse(D2D1::Point2F(float(x),float(y)),float(d),float(d)),ink(c.alpha(float(std::min(1.,step)))));
            built=wanted;
        }
    }
    // ---- Vector paths ------------------------------------------------------
    ComPtr<ID2D1PathGeometry> polyline(const std::vector<D2D1_POINT_2F>& p,bool closed){
        ComPtr<ID2D1PathGeometry> shape;ComPtr<ID2D1GeometrySink> sink;
        if(p.size()<2||!factory_||FAILED(factory_->CreatePathGeometry(shape.GetAddressOf()))||FAILED(shape->Open(sink.GetAddressOf())))return nullptr;
        // Drop points that are within a fraction of a device pixel of the
        // chord: same picture, far fewer joins to stroke.
        const auto kept=simplify(p,float(.18/std::max(.25,scale_)));
        sink->BeginFigure(kept.front(),closed?D2D1_FIGURE_BEGIN_FILLED:D2D1_FIGURE_BEGIN_HOLLOW);
        sink->AddLines(kept.data()+1,UINT32(kept.size()-1));
        sink->EndFigure(closed?D2D1_FIGURE_END_CLOSED:D2D1_FIGURE_END_OPEN);
        if(FAILED(sink->Close()))return nullptr;
        return shape;
    }
    void stroke(ID2D1Geometry* g,const Rgba& c,double width,bool dashed=false){
        if(!active_||!g)return;
        if(dashed){
            if(!dash_stroke_){
                const float dashes[]={6.f,6.f};
                const auto props=D2D1::StrokeStyleProperties(D2D1_CAP_STYLE_FLAT,D2D1_CAP_STYLE_FLAT,D2D1_CAP_STYLE_FLAT,
                    D2D1_LINE_JOIN_ROUND,2.f,D2D1_DASH_STYLE_CUSTOM,0.f);
                factory_->CreateStrokeStyle(&props,dashes,2,dash_stroke_.ReleaseAndGetAddressOf());
            }
            rt_->DrawGeometry(g,ink(c),float(width),dash_stroke_.Get());
        }else rt_->DrawGeometry(g,ink(c),float(width),round_stroke_.Get());
    }
    void stroke(ID2D1Geometry* g,ID2D1Brush* b,double width,float opacity=1.f){
        if(!active_||!g||!b)return;
        b->SetOpacity(opacity);
        rt_->DrawGeometry(g,b,float(width),round_stroke_.Get());
        b->SetOpacity(1.f);
    }
    void area(ID2D1Geometry* g,const Rgba& c){if(active_&&g)rt_->FillGeometry(g,ink(c));}
    void area(ID2D1Geometry* g,ID2D1Brush* b,float opacity=1.f){
        if(!active_||!g||!b)return;
        b->SetOpacity(opacity);rt_->FillGeometry(g,b);b->SetOpacity(1.f);
    }
    // SVG path data (M L H V C S Q A Z, absolute and relative), cached.
    ID2D1PathGeometry* svg(const std::string& d){
        auto found=paths_.find(d);
        if(found!=paths_.end())return found->second.Get();
        ComPtr<ID2D1PathGeometry> shape;ComPtr<ID2D1GeometrySink> sink;
        if(!factory_||FAILED(factory_->CreatePathGeometry(shape.GetAddressOf()))||FAILED(shape->Open(sink.GetAddressOf())))return nullptr;
        parse_svg(d,sink.Get());
        if(FAILED(sink->Close()))return nullptr;
        auto* raw=shape.Get();
        paths_.emplace(d,std::move(shape));
        return raw;
    }
    // Draw a cached SVG path with its view box mapped by scale and offset.
    void icon(const std::string& d,double x,double y,double k,const Rgba& c,double width,bool filled=false){
        auto* g=svg(d);
        if(!active_||!g)return;
        D2D1::Matrix3x2F before;rt_->GetTransform(&before);
        rt_->SetTransform(D2D1::Matrix3x2F::Scale(float(k),float(k))*D2D1::Matrix3x2F::Translation(float(x),float(y))*before);
        if(filled)rt_->FillGeometry(g,ink(c));
        else rt_->DrawGeometry(g,ink(c),float(width),round_stroke_.Get());
        rt_->SetTransform(before);
    }
    // ---- Text -------------------------------------------------------------
    double measure(const wchar_t* text,const Font& f){
        if(!initialize()||!*text)return 0;
        const auto layout=layout_of(text,f,100000.f,1000.f);
        DWRITE_TEXT_METRICS m{};
        return layout&&SUCCEEDED(layout->GetMetrics(&m))?double(m.widthIncludingTrailingWhitespace):0.;
    }
    // Single line centred vertically in the box. Ellipsis when it overflows.
    void text(const wchar_t* str,const Rect& r,const Font& f,const Rgba& c,Align align=Align::left){
        if(!active_||!str||!*str||r.w<=0||r.h<=0)return;
        const auto layout=layout_of(str,f,float(r.w),float(r.h));
        if(!layout)return;
        layout->SetTextAlignment(align==Align::center?DWRITE_TEXT_ALIGNMENT_CENTER:
            align==Align::right?DWRITE_TEXT_ALIGNMENT_TRAILING:DWRITE_TEXT_ALIGNMENT_LEADING);
        layout->SetParagraphAlignment(DWRITE_PARAGRAPH_ALIGNMENT_CENTER);
        DWRITE_TEXT_METRICS m{};
        if(SUCCEEDED(layout->GetMetrics(&m))&&m.widthIncludingTrailingWhitespace>float(r.w)+.6f){
            ComPtr<IDWriteInlineObject> dots;
            DWRITE_TRIMMING trim{DWRITE_TRIMMING_GRANULARITY_CHARACTER,0,0};
            if(SUCCEEDED(writer_->CreateEllipsisTrimmingSign(format(f),dots.GetAddressOf()))){
                layout->SetTextAlignment(DWRITE_TEXT_ALIGNMENT_LEADING);
                layout->SetTrimming(&trim,dots.Get());
            }
        }
        rt_->DrawTextLayout(D2D1::Point2F(float(r.x),float(r.y)),layout.Get(),ink(c));
    }
    // ---- Bitmaps and clipping ---------------------------------------------
    // The pre-rasterized backdrop of the whole window, pixel for pixel. It goes
    // through the render target so nothing depends on what the DC held before.
    void backdrop(const std::uint32_t* pixels,unsigned w,unsigned h,std::uint64_t key){
        if(!active_||!pixels||!w||!h)return;
        if(!backdrop_||backdrop_key_!=key||backdrop_w_!=w||backdrop_h_!=h){
            backdrop_.Reset();
            const auto props=D2D1::BitmapProperties(D2D1::PixelFormat(DXGI_FORMAT_B8G8R8A8_UNORM,D2D1_ALPHA_MODE_PREMULTIPLIED));
            if(FAILED(rt_->CreateBitmap(D2D1::SizeU(w,h),pixels,w*4u,props,backdrop_.GetAddressOf())))return;
            backdrop_key_=key;backdrop_w_=w;backdrop_h_=h;
        }
        rt_->DrawBitmap(backdrop_.Get(),D2D1::RectF(0,0,float(w/scale_),float(h/scale_)),1.f,
                        D2D1_BITMAP_INTERPOLATION_MODE_NEAREST_NEIGHBOR);
    }
    void image(const std::uint32_t* pixels,unsigned w,unsigned h,const Rect& r,bool smooth=true){
        if(!active_||!pixels||!w||!h||r.empty())return;
        ComPtr<ID2D1Bitmap> bmp;
        const auto props=D2D1::BitmapProperties(D2D1::PixelFormat(DXGI_FORMAT_B8G8R8A8_UNORM,D2D1_ALPHA_MODE_PREMULTIPLIED));
        if(SUCCEEDED(rt_->CreateBitmap(D2D1::SizeU(w,h),pixels,w*4u,props,bmp.GetAddressOf())))
            rt_->DrawBitmap(bmp.Get(),d2d(r),1.f,smooth?D2D1_BITMAP_INTERPOLATION_MODE_LINEAR:D2D1_BITMAP_INTERPOLATION_MODE_NEAREST_NEIGHBOR);
    }
    void clip(const Rect& r){if(active_)rt_->PushAxisAlignedClip(d2d(r),D2D1_ANTIALIAS_MODE_PER_PRIMITIVE);}
    void unclip(){if(active_)rt_->PopAxisAlignedClip();}
    // Rounded clip with antialiased edges.
    bool clip_round(const Rect& r,double radius){
        if(!active_||r.empty())return false;
        ComPtr<ID2D1RoundedRectangleGeometry> mask;
        const float rr=float(std::min(radius,std::min(r.w,r.h)/2));
        ComPtr<ID2D1Layer> layer;
        if(FAILED(factory_->CreateRoundedRectangleGeometry(D2D1::RoundedRect(d2d(r),rr,rr),mask.GetAddressOf()))||
           FAILED(rt_->CreateLayer(nullptr,layer.GetAddressOf())))return false;
        rt_->PushLayer(D2D1::LayerParameters(d2d(r),mask.Get()),layer.Get());
        return true;
    }
    void unclip_round(){if(active_)rt_->PopLayer();}

private:
    static bool number_start(char c)noexcept{return (c>='0'&&c<='9')||c=='-'||c=='+'||c=='.';}
    static void skip(const std::string& s,size_t& i)noexcept{while(i<s.size()&&(s[i]==' '||s[i]==','||s[i]=='\n'))++i;}
    static float read(const std::string& s,size_t& i)noexcept{
        skip(s,i);
        double sign=1,value=0;bool dot=false;double place=.1;
        if(i<s.size()&&(s[i]=='-'||s[i]=='+')){if(s[i]=='-')sign=-1;++i;}
        for(;i<s.size();++i){
            const char c=s[i];
            if(c>='0'&&c<='9'){if(dot){value+=(c-'0')*place;place*=.1;}else value=value*10+(c-'0');}
            else if(c=='.'&&!dot)dot=true;
            else break;
        }
        return float(sign*value);
    }
    static int flag(const std::string& s,size_t& i)noexcept{
        skip(s,i);
        if(i>=s.size())return 0;
        return s[i++]=='1';
    }
    // Endpoint to centre conversion of the SVG specification (F.6.5).
    static void flatten_arc(ID2D1GeometrySink* sink,D2D1_POINT_2F from,D2D1_POINT_2F to,
                            double rx,double ry,double degrees,bool large_arc,bool sweep){
        constexpr double pi=3.14159265358979323846;
        rx=std::fabs(rx);ry=std::fabs(ry);
        if(rx<1e-6||ry<1e-6){sink->AddLine(to);return;}
        const double phi=degrees*pi/180.,co=std::cos(phi),si=std::sin(phi);
        const double dx=(from.x-to.x)/2.,dy=(from.y-to.y)/2.;
        const double x1=co*dx+si*dy,y1=-si*dx+co*dy;
        const double fit=x1*x1/(rx*rx)+y1*y1/(ry*ry);
        if(fit>1){rx*=std::sqrt(fit);ry*=std::sqrt(fit);}
        const double den=rx*rx*y1*y1+ry*ry*x1*x1;
        if(den<=0){sink->AddLine(to);return;}
        double k=std::sqrt(std::max(0.,(rx*rx*ry*ry-den)/den));
        if(large_arc==sweep)k=-k;
        const double cxp=k*rx*y1/ry,cyp=-k*ry*x1/rx;
        const double cx=co*cxp-si*cyp+(from.x+to.x)/2.,cy=si*cxp+co*cyp+(from.y+to.y)/2.;
        const double start=std::atan2((y1-cyp)/ry,(x1-cxp)/rx);
        double turn=std::atan2((-y1-cyp)/ry,(-x1-cxp)/rx)-start;
        if(!sweep&&turn>0)turn-=2*pi;
        if(sweep&&turn<0)turn+=2*pi;
        const int steps=std::max(2,int(std::ceil(std::fabs(turn)/(pi/36))));
        std::vector<D2D1_POINT_2F> points{from};
        for(int i=1;i<steps;++i){
            const double a=start+turn*i/steps,c=std::cos(a)*rx,s=std::sin(a)*ry;
            points.push_back(D2D1::Point2F(float(cx+c*co-s*si),float(cy+c*si+s*co)));
        }
        points.push_back(to);
        add_points(sink,points);
    }
    // Ramer-Douglas-Peucker: the ends and every point farther than the
    // tolerance from the simplified line stay.
    static std::vector<D2D1_POINT_2F> simplify(const std::vector<D2D1_POINT_2F>& p,float tolerance){
        if(p.size()<3)return p;
        std::vector<char> keep(p.size(),0);keep.front()=keep.back()=1;
        std::vector<std::pair<size_t,size_t>> pending{{0,p.size()-1}};
        while(!pending.empty()){
            const auto [from,to]=pending.back();pending.pop_back();
            const float dx=p[to].x-p[from].x,dy=p[to].y-p[from].y,length=std::sqrt(dx*dx+dy*dy);
            float worst=tolerance;size_t at=0;
            for(size_t i=from+1;i<to;++i){
                const float ex=p[i].x-p[from].x,ey=p[i].y-p[from].y;
                const float d=length>1e-6f?std::fabs(ex*dy-ey*dx)/length:std::sqrt(ex*ex+ey*ey);
                if(d>worst){worst=d;at=i;}
            }
            if(at){keep[at]=1;pending.push_back({from,at});pending.push_back({at,to});}
        }
        std::vector<D2D1_POINT_2F> out;out.reserve(p.size()/4+2);
        for(size_t i=0;i<p.size();++i)if(keep[i])out.push_back(p[i]);
        return out;
    }
    // Icon curves, in view box units; the first point is already current.
    static void add_points(ID2D1GeometrySink* sink,const std::vector<D2D1_POINT_2F>& points){
        const auto kept=simplify(points,.035f);
        for(size_t i=1;i<kept.size();++i)sink->AddLine(kept[i]);
    }
    static void parse_svg(const std::string& d,ID2D1GeometrySink* sink){
        size_t i=0;char command=0;bool open=false;
        D2D1_POINT_2F at{0,0},start{0,0},control{0,0};bool smooth=false;
        const auto point=[&](bool relative){
            const float x=read(d,i),y=read(d,i);
            return relative?D2D1::Point2F(at.x+x,at.y+y):D2D1::Point2F(x,y);
        };
        const auto ensure=[&]{if(!open){sink->BeginFigure(at,D2D1_FIGURE_BEGIN_FILLED);open=true;}};
        while(true){
            skip(d,i);
            if(i>=d.size())break;
            if(!number_start(d[i]))command=d[i++];
            else if(command=='M')command='L';
            else if(command=='m')command='l';
            const bool rel=command>='a'&&command<='z';
            const char op=rel?char(command-'a'+'A'):command;
            if(op=='Z'){
                if(open){sink->EndFigure(D2D1_FIGURE_END_CLOSED);open=false;}
                at=start;smooth=false;continue;
            }
            if(op=='M'){
                if(open){sink->EndFigure(D2D1_FIGURE_END_OPEN);open=false;}
                at=point(rel);start=at;smooth=false;ensure();
                continue;
            }
            ensure();
            // Curves and arcs are flattened here: tiny icons, identical
            // result on every Direct2D implementation at any scale.
            const auto cubic=[&](D2D1_POINT_2F a,D2D1_POINT_2F b,D2D1_POINT_2F c,D2D1_POINT_2F e){
                std::vector<D2D1_POINT_2F> points{a};
                for(int step=1;step<=24;++step){
                    const float t=step/24.f,u=1-t,w0=u*u*u,w1=3*u*u*t,w2=3*u*t*t,w3=t*t*t;
                    points.push_back(D2D1::Point2F(w0*a.x+w1*b.x+w2*c.x+w3*e.x,w0*a.y+w1*b.y+w2*c.y+w3*e.y));
                }
                add_points(sink,points);
            };
            if(op=='L'){at=point(rel);sink->AddLine(at);smooth=false;}
            else if(op=='H'){const float x=read(d,i);at.x=rel?at.x+x:x;sink->AddLine(at);smooth=false;}
            else if(op=='V'){const float y=read(d,i);at.y=rel?at.y+y:y;sink->AddLine(at);smooth=false;}
            else if(op=='C'||op=='S'){
                D2D1_POINT_2F c1=at;
                if(op=='C')c1=point(rel);
                else if(smooth)c1=D2D1::Point2F(2*at.x-control.x,2*at.y-control.y);
                const auto c2=point(rel),end=point(rel);
                cubic(at,c1,c2,end);
                control=c2;at=end;smooth=true;
            }else if(op=='Q'){
                const auto c=point(rel),end=point(rel);
                cubic(at,D2D1::Point2F(at.x+2.f/3*(c.x-at.x),at.y+2.f/3*(c.y-at.y)),
                      D2D1::Point2F(end.x+2.f/3*(c.x-end.x),end.y+2.f/3*(c.y-end.y)),end);
                at=end;smooth=false;
            }else if(op=='A'){
                const float rx=read(d,i),ry=read(d,i),rotation=read(d,i);
                const int large_arc=flag(d,i),sweep=flag(d,i);
                const auto end=point(rel);
                flatten_arc(sink,at,end,rx,ry,rotation,large_arc!=0,sweep!=0);
                at=end;smooth=false;
            }else break;
        }
        if(open)sink->EndFigure(D2D1_FIGURE_END_OPEN);
    }
};
}
