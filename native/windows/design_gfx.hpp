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
#include <unordered_map>
#include <ljeq/damage_grid.hpp>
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
    int first=0,last=0;       // rows to paint: several threads share the work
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
        for(int y=first;y<last;++y){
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
        b.x0=std::max(0,int(std::floor(x-g))-1);b.y0=std::max(first,int(std::floor(y-g))-1);
        b.x1=std::min(width,int(std::ceil(x+w+g))+1);b.y1=std::min(last,int(std::ceil(y+h+g))+1);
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
using ljeq::damage::Key;using ljeq::damage::mix;
constexpr Key mix(Key h,const Rgba& c)noexcept{return mix(mix(mix(mix(h,c.r),c.g),c.b),c.a);}
constexpr Key mix(Key h,const Rect& r)noexcept{return mix(mix(mix(mix(h,r.x),r.y),r.w),r.h);}

// A line or filled outline in design units. Direct2D only sees it when some
// part of it is really drawn.
class Shape {
    friend class Gfx;
    std::vector<D2D1_POINT_2F> points;
    bool closed=false;
    mutable ComPtr<ID2D1PathGeometry> path;
public:
    const Shape* Get()const noexcept{return this;}
};
// Linear gradient between two points, also built on demand.
class Paint {
    friend class Gfx;
    double x0=0,y0=0,x1=0,y1=0;
    std::vector<Stop> list;
    Key key=0;
    mutable ComPtr<ID2D1LinearGradientBrush> brush;
public:
    const Paint* Get()const noexcept{return this;}
};

// ---- Direct2D canvas in design units ------------------------------------------
// It draws, or only records which tiles each command touches (see begin_record).
class Gfx {
    ComPtr<ID2D1Factory> factory_;
    ComPtr<IDWriteFactory> writer_;
    ComPtr<ID2D1DCRenderTarget> dc_;
    ComPtr<ID2D1RenderTarget> rt_;          // dc_, or layer_ while it is drawn
    ComPtr<ID2D1BitmapRenderTarget> layer_; // still content over the live graph
    ComPtr<ID2D1SolidColorBrush> solid_;
    ComPtr<ID2D1StrokeStyle> round_stroke_,dash_stroke_;
    std::map<std::pair<unsigned,int>,ComPtr<IDWriteTextFormat>> formats_;
    struct Icon {ComPtr<ID2D1PathGeometry> path;Rect box;};
    std::map<std::string,Icon,std::less<>> paths_;
    // Results that repeat from frame to frame. Cleared when they grow too much.
    struct Line {ComPtr<IDWriteTextLayout> layout;float baseline=-1;};
    std::unordered_map<Key,Line> layouts_;
    std::unordered_map<Key,double> widths_;
    std::unordered_map<Key,ComPtr<ID2D1GradientStopCollection>> stops_;
    std::unordered_map<Key,ComPtr<ID2D1Bitmap>> images_,glows_;
    ComPtr<ID2D1Bitmap> backdrop_;
    std::uint64_t backdrop_key_=0;
    unsigned backdrop_w_=0,backdrop_h_=0;
    IDWriteFontCollection* fonts_=nullptr;
    bool active_=false;
    double scale_=1;
    ljeq::damage::Grid* record_=nullptr;
    Rect area_;                 // design units that are being drawn
    struct Clip {Rect box;Key key;};
    std::vector<Clip> clips_;

    static D2D1_COLOR_F d2d(const Rgba& c)noexcept{return D2D1::ColorF(c.r,c.g,c.b,c.a);}
    static D2D1_RECT_F d2d(const Rect& r)noexcept{
        return D2D1::RectF(float(r.x),float(r.y),float(r.right()),float(r.bottom()));
    }
    ID2D1SolidColorBrush* ink(const Rgba& c){solid_->SetColor(d2d(c));return solid_.Get();}
    static Rect cut(const Rect& a,const Rect& b)noexcept{
        const double x=std::max(a.x,b.x),y=std::max(a.y,b.y);
        return {x,y,std::min(a.right(),b.right())-x,std::min(a.bottom(),b.bottom())-y};
    }
    // Pixels touched by a design rectangle, antialiased edges included.
    ljeq::damage::Area pixels(const Rect& r)const noexcept{
        const auto at=[&](double v){return int(std::clamp(v*scale_,-1e6,1e6));};
        return r.empty()?ljeq::damage::Area{}:ljeq::damage::Area{at(r.x)-1,at(r.y)-1,at(r.right())+2,at(r.bottom())+2};
    }
    // Every command passes here with the rectangle it may touch. While
    // recording it leaves its fingerprint and returns false; while drawing it
    // says whether any of it can be seen.
    template<class... Parts> bool visit(const Rect& bounds,unsigned kind,const Parts&... parts){
        if(!active_)return false;
        const Rect box=clips_.empty()?bounds:cut(bounds,clips_.back().box);
        if(box.empty())return false;
        if(!record_)return box.inset(-2./scale_).intersects(area_);
        Key key=mix(clips_.empty()?Key(3):clips_.back().key,kind);
        ((key=mix(key,parts)),...);
        record_->add(pixels(box),key);
        return false;
    }
    bool visit_path(const Shape& s,double margin,unsigned kind,Key style){
        if(!active_||s.points.size()<2)return false;
        const Rect everything{-1e5,-1e5,2e5,2e5};
        const Rect box=clips_.empty()?everything:clips_.back().box;
        if(box.empty())return false;
        if(!record_)return box.intersects(area_);
        std::vector<ljeq::damage::Grid::Point> at(s.points.size());
        for(std::size_t i=0;i<at.size();++i)at[i]={float(s.points[i].x*scale_),float(s.points[i].y*scale_)};
        const Key key=mix(mix(clips_.empty()?Key(3):clips_.back().key,kind),style);
        record_->add_path(at,s.closed,margin*scale_+1.5,pixels(box),key);
        return false;
    }
    static Key text_key(const wchar_t* text,const Font& f)noexcept{
        Key key=mix(mix(mix(Key(11),unsigned(f.face)),f.size),f.tracking);
        Key part=0;unsigned n=0;
        for(;*text;++text){part=part<<16|Key(std::uint16_t(*text));if(++n%4==0)key=mix(key,part);}
        return mix(mix(key,part),n);
    }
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
    void drop_device()noexcept{
        solid_.Reset();backdrop_.Reset();layer_.Reset();stops_.clear();images_.clear();glows_.clear();rt_.Reset();dc_.Reset();
    }
public:
    bool initialize(){
        if(rt_&&solid_&&round_stroke_)return true;
        if(!factory_&&FAILED(D2D1CreateFactory(D2D1_FACTORY_TYPE_SINGLE_THREADED,factory_.ReleaseAndGetAddressOf())))return false;
        if(!writer_&&FAILED(DWriteCreateFactory(DWRITE_FACTORY_TYPE_SHARED,__uuidof(IDWriteFactory),
            reinterpret_cast<IUnknown**>(writer_.ReleaseAndGetAddressOf()))))return false;
        fonts::register_gdi();
        fonts_=fonts::collection(writer_.Get());
        if(!rt_){
            const auto props=D2D1::RenderTargetProperties(D2D1_RENDER_TARGET_TYPE_DEFAULT,
                D2D1::PixelFormat(DXGI_FORMAT_B8G8R8A8_UNORM,D2D1_ALPHA_MODE_PREMULTIPLIED),96.f,96.f);
            if(FAILED(factory_->CreateDCRenderTarget(&props,dc_.ReleaseAndGetAddressOf())))return false;
            rt_=dc_;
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
        drop_device();
    }
    // Record the following commands in `grid` instead of drawing them.
    bool begin_record(ljeq::damage::Grid& grid,double scale){
        if(active_||!initialize())return false;
        record_=&grid;scale_=scale;clips_.clear();active_=true;return true;
    }
    void end_record()noexcept{if(record_){record_=nullptr;active_=false;}}
    // `pixels` selects the part of the DC to paint; the canvas is design
    // units of the whole window, so only the offset changes.
    bool begin(HDC dc,const RECT& pixels,double scale){
        if(active_||pixels.right<=pixels.left||pixels.bottom<=pixels.top||!initialize())return false;
        if(FAILED(dc_->BindDC(dc,&pixels)))return false;
        scale_=scale;clips_.clear();
        area_={pixels.left/scale,pixels.top/scale,(pixels.right-pixels.left)/scale,(pixels.bottom-pixels.top)/scale};
        if(layouts_.size()>1500)layouts_.clear();
        if(stops_.size()>400)stops_.clear();
        if(images_.size()>24)images_.clear();
        if(glows_.size()>64)glows_.clear();
        // Whole pixels for the offset, so that a part of the window looks
        // exactly like the same part of a complete paint.
        const float k=static_cast<float>(scale);
        rt_->SetDpi(96.f,96.f);
        rt_->SetTransform(D2D1::Matrix3x2F(k,0.f,0.f,k,float(-pixels.left),float(-pixels.top)));
        rt_->SetAntialiasMode(D2D1_ANTIALIAS_MODE_PER_PRIMITIVE);
        rt_->SetTextAntialiasMode(D2D1_TEXT_ANTIALIAS_MODE_GRAYSCALE);
        rt_->BeginDraw();active_=true;return true;
    }
    bool end(){
        if(!active_||record_)return false;
        active_=false;
        if(FAILED(rt_->EndDraw())){drop_device();return false;}
        return true;
    }
    // Redirect drawing to a transparent bitmap of the same size and position
    // as the bound area, kept until the next begin_layer.
    bool begin_layer(unsigned w,unsigned h){
        if(!active_||record_||rt_.Get()!=static_cast<ID2D1RenderTarget*>(dc_.Get())||!w||!h)return false;
        layer_.Reset();
        const auto size=D2D1::SizeF(float(w),float(h));
        const auto pixels=D2D1::SizeU(w,h);
        const auto format=D2D1::PixelFormat(DXGI_FORMAT_B8G8R8A8_UNORM,D2D1_ALPHA_MODE_PREMULTIPLIED);
        if(FAILED(dc_->CreateCompatibleRenderTarget(&size,&pixels,&format,D2D1_COMPATIBLE_RENDER_TARGET_OPTIONS_NONE,layer_.GetAddressOf())))return false;
        D2D1::Matrix3x2F place;dc_->GetTransform(&place);
        layer_->SetDpi(96.f,96.f);layer_->SetTransform(place);
        layer_->SetAntialiasMode(D2D1_ANTIALIAS_MODE_PER_PRIMITIVE);
        layer_->SetTextAntialiasMode(D2D1_TEXT_ANTIALIAS_MODE_GRAYSCALE);
        layer_->BeginDraw();layer_->Clear(D2D1::ColorF(0,0.f));
        rt_=layer_;return true;
    }
    bool end_layer(){
        if(!layer_)return false;
        rt_=dc_;
        if(FAILED(layer_->EndDraw())){layer_.Reset();return false;}
        return true;
    }
    bool has_layer()const noexcept{return layer_!=nullptr;}
    bool draw_layer(double x,double y){
        ComPtr<ID2D1Bitmap> image;
        if(!active_||record_||!layer_||FAILED(layer_->GetBitmap(image.GetAddressOf())))return false;
        const auto size=layer_->GetPixelSize();
        rt_->DrawBitmap(image.Get(),D2D1::RectF(float(x),float(y),float(x+size.width/scale_),float(y+size.height/scale_)),
                        1.f,D2D1_BITMAP_INTERPOLATION_MODE_NEAREST_NEIGHBOR);
        return true;
    }
    double scale()const noexcept{return scale_;}
    bool active()const noexcept{return active_;}
    // Snap a design coordinate to the middle of a device pixel.
    float crisp(double v)const noexcept{return float((std::floor(v*scale_)+.5)/scale_);}
    float hairline()const noexcept{return float(std::max(1.,std::floor(scale_+.25))/scale_);}

    void fill(const Rect& r,const Rgba& c){if(!r.empty()&&visit(r,1,r,c))rt_->FillRectangle(d2d(r),ink(c));}
    void fill_round(const Rect& r,double radius,const Rgba& c){
        if(r.empty()||!visit(r,2,r,radius,c))return;
        const float rr=float(std::min(radius,std::min(r.w,r.h)/2));
        rt_->FillRoundedRectangle(D2D1::RoundedRect(d2d(r),rr,rr),ink(c));
    }
    // Border inside the box, as CSS draws it.
    void border(const Rect& r,double radius,const Rgba& c,double width=1.){
        if(r.empty()||!visit(r,3,r,radius,c,width))return;
        const double w=std::max(double(hairline()),width);
        const auto in=r.inset(w/2);
        const float rr=float(std::max(0.,std::min(radius,std::min(r.w,r.h)/2)-w/2));
        rt_->DrawRoundedRectangle(D2D1::RoundedRect(d2d(in),rr,rr),ink(c),float(w));
    }
    void line(double x0,double y0,double x1,double y1,const Rgba& c,double width=1.){
        const Rect box=Rect{std::min(x0,x1),std::min(y0,y1),std::abs(x1-x0),std::abs(y1-y0)}.inset(-width);
        if(visit(box,4,x0,y0,x1,y1,c,width))
            rt_->DrawLine(D2D1::Point2F(float(x0),float(y0)),D2D1::Point2F(float(x1),float(y1)),ink(c),float(width),round_stroke_.Get());
    }
    // Hairline grid: aligned to device pixels.
    void vline(double x,double y0,double y1,const Rgba& c){
        const float at=crisp(x);
        if(visit(Rect{at-1.,y0,2.,y1-y0},5,at,y0,y1,c))
            rt_->DrawLine(D2D1::Point2F(at,float(y0)),D2D1::Point2F(at,float(y1)),ink(c),hairline());
    }
    void hline(double x0,double x1,double y,const Rgba& c){
        const float at=crisp(y);
        if(visit(Rect{x0,at-1.,x1-x0,2.},6,at,x0,x1,c))
            rt_->DrawLine(D2D1::Point2F(float(x0),at),D2D1::Point2F(float(x1),at),ink(c),hairline());
    }
    static Rect round_box(double x,double y,double radius)noexcept{return {x-radius,y-radius,radius*2,radius*2};}
    void circle(double x,double y,double radius,const Rgba& c){
        if(radius>0&&visit(round_box(x,y,radius),7,x,y,radius,c))
            rt_->FillEllipse(D2D1::Ellipse(D2D1::Point2F(float(x),float(y)),float(radius),float(radius)),ink(c));
    }
    void ring(double x,double y,double radius,const Rgba& c,double width){
        if(radius>0&&visit(round_box(x,y,radius+width),8,x,y,radius,c,width))
            rt_->DrawEllipse(D2D1::Ellipse(D2D1::Point2F(float(x),float(y)),float(radius),float(radius)),ink(c),float(width));
    }
    template<class List> static Key stops_key(const List& list)noexcept{
        Key key=13;for(const auto& s:list)key=mix(mix(key,s.at),s.color);return key;
    }
    template<class List> ID2D1GradientStopCollection* stops(const List& list,Key key){
        if(const auto found=stops_.find(key);found!=stops_.end())return found->second.Get();
        std::vector<D2D1_GRADIENT_STOP> raw;raw.reserve(list.size());
        for(const auto& s:list)raw.push_back({s.at,d2d(s.color)});
        ComPtr<ID2D1GradientStopCollection> out;
        if(raw.empty()||FAILED(rt_->CreateGradientStopCollection(raw.data(),UINT32(raw.size()),out.GetAddressOf())))return nullptr;
        return stops_.emplace(key,std::move(out)).first->second.Get();
    }
    Paint linear(double x0,double y0,double x1,double y1,std::initializer_list<Stop> list){
        Paint out;out.x0=x0;out.y0=y0;out.x1=x1;out.y1=y1;out.list=list;
        out.key=mix(mix(mix(mix(stops_key(list),x0),y0),x1),y1);
        return out;
    }
    ID2D1Brush* brush(const Paint& p){
        if(!p.brush){
            auto* colors=stops(p.list,stops_key(p.list));
            if(!colors||FAILED(rt_->CreateLinearGradientBrush(D2D1::LinearGradientBrushProperties(
                D2D1::Point2F(float(p.x0),float(p.y0)),D2D1::Point2F(float(p.x1),float(p.y1))),colors,p.brush.GetAddressOf())))return nullptr;
        }
        return p.brush.Get();
    }
    // Vertical gradient inside a rounded rectangle (CSS 180deg).
    void vertical(const Rect& r,double radius,std::initializer_list<Stop> list){
        if(r.empty()||!visit(r,9,r,radius,stops_key(list)))return;
        const auto paint=linear(r.x,r.y,r.x,r.bottom(),list);
        if(auto* b=brush(paint)){
            const float rr=float(std::min(radius,std::min(r.w,r.h)/2));
            rt_->FillRoundedRectangle(D2D1::RoundedRect(d2d(r),rr,rr),b);
        }
    }
    // CSS 135deg gradient.
    void diagonal(const Rect& r,double radius,std::initializer_list<Stop> list){
        if(r.empty()||!visit(r,10,r,radius,stops_key(list)))return;
        const double half=(r.w+r.h)/4;
        const auto paint=linear(r.cx()-half,r.cy()-half,r.cx()+half,r.cy()+half,list);
        if(auto* b=brush(paint)){
            const float rr=float(std::min(radius,std::min(r.w,r.h)/2));
            rt_->FillRoundedRectangle(D2D1::RoundedRect(d2d(r),rr,rr),b);
        }
    }
    // Radial gradient: centre, radius and focal offset.
    void radial(double cx,double cy,double rx,double ry,double dx,double dy,std::initializer_list<Stop> list,double clip_radius=0){
        if(rx<=0||ry<=0)return;
        const double ex=clip_radius>0?clip_radius:rx,ey=clip_radius>0?clip_radius:ry;
        const Key key=stops_key(list);
        if(!visit(Rect{cx-ex,cy-ey,ex*2,ey*2},11,cx,cy,rx,ry,dx,dy,ex,key))return;
        auto* colors=stops(list,key);ComPtr<ID2D1RadialGradientBrush> b;
        if(!colors||FAILED(rt_->CreateRadialGradientBrush(D2D1::RadialGradientBrushProperties(
            D2D1::Point2F(float(cx),float(cy)),D2D1::Point2F(float(dx),float(dy)),float(rx),float(ry)),colors,b.GetAddressOf())))return;
        rt_->FillEllipse(D2D1::Ellipse(D2D1::Point2F(float(cx),float(cy)),float(ex),float(ey)),b.Get());
    }
    // Circle filled with a radial gradient whose centre may be off the circle's.
    void disc(double x,double y,double radius,double gx,double gy,double gradient_radius,std::initializer_list<Stop> list){
        if(radius<=0||gradient_radius<=0)return;
        const Key key=stops_key(list);
        if(!visit(round_box(x,y,radius),12,x,y,radius,gx,gy,gradient_radius,key))return;
        auto* colors=stops(list,key);ComPtr<ID2D1RadialGradientBrush> b;
        if(!colors||FAILED(rt_->CreateRadialGradientBrush(D2D1::RadialGradientBrushProperties(
            D2D1::Point2F(float(gx),float(gy)),D2D1::Point2F(0,0),float(gradient_radius),float(gradient_radius)),colors,b.GetAddressOf())))return;
        rt_->FillEllipse(D2D1::Ellipse(D2D1::Point2F(float(x),float(y)),float(radius),float(radius)),b.Get());
    }
    // Soft glow of a disc (CSS box-shadow 0 0 blur color), gaussian falloff.
    void glow(double x,double y,double radius,double blur,const Rgba& c){
        const double sigma=std::max(.5,blur/2.),outer=radius+sigma*2.2,inner=std::max(0.,radius-sigma*1.6);
        if(outer<=0||c.a<=0||!visit(round_box(x,y,outer),13,x,y,radius,blur,c))return;
        // Computed once per size and colour, then drawn as a small picture.
        const int half=int(std::ceil(outer*scale_))+1,side=half*2;
        const Key key=mix(mix(mix(mix(Key(23),radius),blur),c),scale_);
        auto& picture=glows_[key];
        if(!picture){
            // Alpha by distance: four samples per pixel along the radius.
            std::vector<float> profile(size_t(half)*4+8);
            for(size_t i=0;i<profile.size();++i){
                const double d=std::max(inner,double(i)/4./scale_);
                const double edge=std::clamp((outer-double(i)/4./scale_)*scale_+.5,0.,1.);
                profile[i]=float(c.a*.5*std::erfc((d-radius)/(sigma*1.41421356))*edge);
            }
            std::vector<std::uint32_t> pixels(size_t(side)*size_t(side));
            for(int py=0;py<half;++py)for(int px=0;px<half;++px){
                const float dx=float(half-px)-.5f,dy=float(half-py)-.5f;
                const float at=std::sqrt(dx*dx+dy*dy)*4.f;
                const auto i=size_t(at);
                if(i+1>=profile.size())continue;
                const float alpha=profile[i]+(profile[i+1]-profile[i])*(at-float(i));
                const auto part=[&](float v){return std::uint32_t(std::clamp(v*alpha*255.f+.5f,0.f,255.f));};
                const std::uint32_t value=part(1.f)<<24|part(c.r)<<16|part(c.g)<<8|part(c.b);
                for(const int row:{py,side-1-py})for(const int col:{px,side-1-px})pixels[size_t(row)*size_t(side)+size_t(col)]=value;
            }
            const auto props=D2D1::BitmapProperties(D2D1::PixelFormat(DXGI_FORMAT_B8G8R8A8_UNORM,D2D1_ALPHA_MODE_PREMULTIPLIED));
            if(FAILED(rt_->CreateBitmap(D2D1::SizeU(unsigned(side),unsigned(side)),pixels.data(),unsigned(side)*4u,props,picture.GetAddressOf()))){
                glows_.erase(key);return;
            }
        }
        const double w=half/scale_;
        rt_->DrawBitmap(picture.Get(),d2d(Rect{x-w,y-w,w*2,w*2}),1.f,D2D1_BITMAP_INTERPOLATION_MODE_LINEAR);
    }
    // ---- Vector paths ------------------------------------------------------
    Shape polyline(std::vector<D2D1_POINT_2F> p,bool closed){
        Shape out;out.points=std::move(p);out.closed=closed;return out;
    }
    ID2D1Geometry* geometry(const Shape& s){
        if(s.path)return s.path.Get();
        ComPtr<ID2D1PathGeometry> shape;ComPtr<ID2D1GeometrySink> sink;
        if(s.points.size()<2||!factory_||FAILED(factory_->CreatePathGeometry(shape.GetAddressOf()))||FAILED(shape->Open(sink.GetAddressOf())))return nullptr;
        // Drop points that are within a fraction of a device pixel of the
        // chord: same picture, far fewer joins to stroke.
        const auto kept=simplify(s.points,float(.18/std::max(.25,scale_)));
        sink->BeginFigure(kept.front(),s.closed?D2D1_FIGURE_BEGIN_FILLED:D2D1_FIGURE_BEGIN_HOLLOW);
        sink->AddLines(kept.data()+1,UINT32(kept.size()-1));
        sink->EndFigure(s.closed?D2D1_FIGURE_END_CLOSED:D2D1_FIGURE_END_OPEN);
        if(FAILED(sink->Close()))return nullptr;
        s.path=std::move(shape);
        return s.path.Get();
    }
    void stroke(const Shape* s,const Rgba& c,double width,bool dashed=false){
        if(!s||!visit_path(*s,width/2,14,mix(mix(mix(Key(1),c),width),dashed)))return;
        auto* g=geometry(*s);
        if(!g)return;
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
    void stroke(const Shape* s,const Paint* p,double width,float opacity=1.f){
        if(!s||!p||!visit_path(*s,width/2,15,mix(mix(p->key,width),opacity)))return;
        auto* g=geometry(*s);auto* b=brush(*p);
        if(!g||!b)return;
        b->SetOpacity(opacity);
        rt_->DrawGeometry(g,b,float(width),round_stroke_.Get());
        b->SetOpacity(1.f);
    }
    void area(const Shape* s,const Rgba& c){
        if(!s||!visit_path(*s,0,16,mix(Key(1),c)))return;
        if(auto* g=geometry(*s))rt_->FillGeometry(g,ink(c));
    }
    void area(const Shape* s,const Paint* p,float opacity=1.f){
        if(!s||!p||!visit_path(*s,0,17,mix(p->key,opacity)))return;
        auto* g=geometry(*s);auto* b=brush(*p);
        if(!g||!b)return;
        b->SetOpacity(opacity);rt_->FillGeometry(g,b);b->SetOpacity(1.f);
    }
    // SVG path data (M L H V C S Q A Z, absolute and relative), cached.
    const Icon* svg(const char* d){
        auto found=paths_.find(std::string_view(d));
        if(found!=paths_.end())return &found->second;
        ComPtr<ID2D1PathGeometry> shape;ComPtr<ID2D1GeometrySink> sink;
        if(!factory_||FAILED(factory_->CreatePathGeometry(shape.GetAddressOf()))||FAILED(shape->Open(sink.GetAddressOf())))return nullptr;
        parse_svg(d,sink.Get());
        if(FAILED(sink->Close()))return nullptr;
        Icon made;D2D1_RECT_F box{};
        made.box=SUCCEEDED(shape->GetBounds(nullptr,&box))&&box.right>=box.left?
            Rect{box.left,box.top,double(box.right)-box.left,double(box.bottom)-box.top}:Rect{-50,-50,150,150};
        made.path=std::move(shape);
        return &paths_.emplace(d,std::move(made)).first->second;
    }
    // Draw a cached SVG path with its view box mapped by scale and offset.
    void icon(const char* d,double x,double y,double k,const Rgba& c,double width,bool filled=false){
        if(!active_)return;
        const auto* g=svg(d);
        if(!g)return;
        const Rect box=Rect{x+g->box.x*k,y+g->box.y*k,g->box.w*k,g->box.h*k}.inset(-width*k-1);
        if(!visit(box,18,Key(reinterpret_cast<std::uintptr_t>(g)),x,y,k,c,width,filled))return;
        D2D1::Matrix3x2F before;rt_->GetTransform(&before);
        rt_->SetTransform(D2D1::Matrix3x2F::Scale(float(k),float(k))*D2D1::Matrix3x2F::Translation(float(x),float(y))*before);
        if(filled)rt_->FillGeometry(g->path.Get(),ink(c));
        else rt_->DrawGeometry(g->path.Get(),ink(c),float(width),round_stroke_.Get());
        rt_->SetTransform(before);
    }
    // ---- Text -------------------------------------------------------------
    double measure(const wchar_t* text,const Font& f){
        if(!*text||!initialize())return 0;
        const Key key=text_key(text,f);
        if(const auto found=widths_.find(key);found!=widths_.end())return found->second;
        const auto layout=layout_of(text,f,100000.f,1000.f);
        DWRITE_TEXT_METRICS m{};
        if(!layout||FAILED(layout->GetMetrics(&m)))return 0;
        if(widths_.size()>4000)widths_.clear();
        return widths_[key]=double(m.widthIncludingTrailingWhitespace);
    }
    // Single line centred vertically in the box. Ellipsis when it overflows.
    void text(const wchar_t* str,const Rect& r,const Font& f,const Rgba& c,Align align=Align::left){
        if(!active_||!str||!*str||r.w<=0||r.h<=0)return;
        const Key what=mix(mix(mix(text_key(str,f),r.w),r.h),unsigned(align));
        const double tall=std::max(r.h,f.size*1.7);
        if(!visit(Rect{r.x-4,r.cy()-tall/2,r.w+8,tall},19,what,r.x,r.y,c))return;
        auto found=layouts_.find(what);
        if(found==layouts_.end()){
            auto layout=layout_of(str,f,float(r.w),float(r.h));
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
            Line made;DWRITE_LINE_METRICS line{};UINT32 lines=0;DWRITE_TEXT_METRICS at{};
            if(SUCCEEDED(layout->GetLineMetrics(&line,1,&lines))&&lines==1&&SUCCEEDED(layout->GetMetrics(&at)))
                made.baseline=at.top+line.baseline;
            made.layout=std::move(layout);
            found=layouts_.emplace(what,std::move(made)).first;
        }
        // Rest the baseline on a whole pixel here: left to the renderer, the
        // rounding could change with the part of the window being painted.
        const auto& made=found->second;
        double y=r.y;
        if(made.baseline>=0)y=(std::floor((r.y+made.baseline)*scale_+.5)+.02)/scale_-made.baseline;
        rt_->DrawTextLayout(D2D1::Point2F(float(r.x),float(y)),made.layout.Get(),ink(c),
                            made.baseline>=0?D2D1_DRAW_TEXT_OPTIONS_NO_SNAP:D2D1_DRAW_TEXT_OPTIONS_NONE);
    }
    // ---- Bitmaps and clipping ---------------------------------------------
    // The pre-rasterized backdrop of the whole window, pixel for pixel. It goes
    // through the render target so nothing depends on what the DC held before.
    void backdrop(const std::uint32_t* pixels,unsigned w,unsigned h,std::uint64_t key){
        if(!active_||record_||!pixels||!w||!h)return;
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
        Key key=mix(mix(Key(17),w),h);
        for(std::size_t i=0,n=std::size_t(w)*h;i+1<n;i+=2)key=mix(key,Key(pixels[i])<<32|pixels[i+1]);
        if(!visit(r,20,r,key,smooth))return;
        auto& bmp=images_[key];
        const auto props=D2D1::BitmapProperties(D2D1::PixelFormat(DXGI_FORMAT_B8G8R8A8_UNORM,D2D1_ALPHA_MODE_PREMULTIPLIED));
        if(!bmp&&FAILED(rt_->CreateBitmap(D2D1::SizeU(w,h),pixels,w*4u,props,bmp.GetAddressOf()))){images_.erase(key);return;}
        rt_->DrawBitmap(bmp.Get(),d2d(r),1.f,smooth?D2D1_BITMAP_INTERPOLATION_MODE_LINEAR:D2D1_BITMAP_INTERPOLATION_MODE_NEAREST_NEIGHBOR);
    }
private:
    void push_clip(const Rect& r,double radius){
        const Key before=clips_.empty()?Key(3):clips_.back().key;
        clips_.push_back({clips_.empty()?r:cut(r,clips_.back().box),mix(mix(before,r),radius)});
    }
public:
    void clip(const Rect& r){
        if(!active_)return;
        push_clip(r,0);
        if(!record_)rt_->PushAxisAlignedClip(d2d(r),D2D1_ANTIALIAS_MODE_PER_PRIMITIVE);
    }
    void unclip(){
        if(!active_||clips_.empty())return;
        clips_.pop_back();
        if(!record_)rt_->PopAxisAlignedClip();
    }
    // Rounded clip with antialiased edges. False when nothing would be seen.
    bool clip_round(const Rect& r,double radius){
        if(!active_||r.empty())return false;
        if(!record_){
            if(!r.intersects(area_))return false;
            ComPtr<ID2D1RoundedRectangleGeometry> mask;
            const float rr=float(std::min(radius,std::min(r.w,r.h)/2));
            ComPtr<ID2D1Layer> layer;
            if(FAILED(factory_->CreateRoundedRectangleGeometry(D2D1::RoundedRect(d2d(r),rr,rr),mask.GetAddressOf()))||
               FAILED(rt_->CreateLayer(nullptr,layer.GetAddressOf())))return false;
            rt_->PushLayer(D2D1::LayerParameters(d2d(r),mask.Get()),layer.Get());
        }
        push_clip(r,radius);
        return true;
    }
    void unclip_round(){
        if(!active_||clips_.empty())return;
        clips_.pop_back();
        if(!record_)rt_->PopLayer();
    }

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
// One canvas for the main window, its menus and the mixer. Creating another
// one starts a new graphics device, which is slow. It lives until the process
// ends: releasing COM objects from static destructors is not safe.
inline Gfx& shared(){
    static Gfx* const canvas=new Gfx;
    return *canvas;
}
}
