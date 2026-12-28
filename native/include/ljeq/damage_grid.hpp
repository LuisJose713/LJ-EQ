#pragma once
// Which parts of a picture changed since it was last drawn. The window is
// split into tiles; every drawing command leaves its fingerprint in the tiles
// it touches. A tile with the same fingerprint holds the same picture, so it
// needs neither drawing nor copying.
#include <algorithm>
#include <bit>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <span>
#include <vector>

namespace ljeq::damage {
struct Area {
    int left=0,top=0,right=0,bottom=0;
    constexpr bool empty()const noexcept{return right<=left||bottom<=top;}
    constexpr bool touches(const Area& o)const noexcept{
        return left<o.right&&o.left<right&&top<o.bottom&&o.top<bottom;
    }
    constexpr std::int64_t size()const noexcept{return empty()?0:std::int64_t(right-left)*(bottom-top);}
    constexpr Area join(const Area& o)const noexcept{
        return {std::min(left,o.left),std::min(top,o.top),std::max(right,o.right),std::max(bottom,o.bottom)};
    }
    friend constexpr bool operator==(const Area&,const Area&)=default;
};
// ---- Fingerprints --------------------------------------------------------
using Key=std::uint64_t;
constexpr Key mix(Key h,Key v)noexcept{
    h^=v+0x9E3779B97F4A7C15ull+(h<<6)+(h>>2);
    h*=0xFF51AFD7ED558CCDull;
    return h^(h>>32);
}
constexpr Key mix(Key h,double v)noexcept{return mix(h,std::bit_cast<Key>(v));}
constexpr Key mix(Key h,float v)noexcept{return mix(h,Key(std::bit_cast<std::uint32_t>(v)));}
constexpr Key mix(Key h,unsigned v)noexcept{return mix(h,Key(v));}
constexpr Key mix(Key h,int v)noexcept{return mix(h,Key(std::uint32_t(v)));}
constexpr Key mix(Key h,bool v)noexcept{return mix(h,Key(v));}

class Grid {
    int width_=0,height_=0,tile_=0,cols_=0,rows_=0;
    std::vector<Key> next_;
    template<class Visit> void tiles(const Area& a,Visit visit)const{
        if(!tile_||a.empty())return;
        const int x0=std::max(0,a.left/tile_),y0=std::max(0,a.top/tile_);
        const int x1=std::min(cols_,(a.right+tile_-1)/tile_),y1=std::min(rows_,(a.bottom+tile_-1)/tile_);
        for(int y=y0;y<y1;++y)for(int x=x0;x<x1;++x)visit(std::size_t(y)*cols_+x,x,y);
    }
public:
    // What a surface holds, tile by tile. Zero: unknown.
    using Held=std::vector<Key>;
    Held scene,window;
    // True when the size changed and everything was forgotten.
    bool ensure(int width,int height,int tile){
        tile=std::max(8,tile);
        if(width==width_&&height==height_&&tile==tile_)return false;
        width_=std::max(0,width);height_=std::max(0,height);tile_=tile;
        cols_=(width_+tile-1)/tile;rows_=(height_+tile-1)/tile;
        const auto n=std::size_t(cols_)*rows_;
        next_.assign(n,0);scene.assign(n,0);window.assign(n,0);
        return true;
    }
    void begin(Key seed){std::fill(next_.begin(),next_.end(),mix(Key(1),seed));}
    // One drawing command over an area in pixels.
    void add(const Area& a,Key command){
        if(a.right<=0||a.bottom<=0)return;
        const Area inside{std::max(0,a.left),std::max(0,a.top),std::min(width_,a.right),std::min(height_,a.bottom)};
        tiles(inside,[&](std::size_t i,int,int){next_[i]=mix(next_[i],command);});
    }
    // A line or filled shape. Each column of tiles only depends on the edges
    // that cross it, so a local change of a curve stays local. Movements below
    // 1/32 of a pixel are not visible and do not count.
    struct Point {float x=0,y=0;};
    void add_path(std::span<const Point> p,bool closed,double margin,const Area& clip,Key command){
        if(p.size()<2||!tile_||clip.empty())return;
        struct Column {Key key=0;float low=1e9f,high=-1e9f;};
        std::vector<Column> columns(static_cast<std::size_t>(cols_));
        const float m=float(margin);
        // Truncation after a shift into the positive range: this runs for
        // thousands of points on every paint.
        const auto quantum=[](float v){return Key(std::uint32_t(std::int32_t((std::clamp(v,-1e6f,1e6f)+1e6f)*32.f+.5f)));};
        const float per_tile=1.f/float(tile_);
        const auto edge=[&](const Point& a,const Point& b){
            const Key key=mix(mix(quantum(a.x)<<32|quantum(a.y),quantum(b.x)<<32|quantum(b.y)),command);
            const int from=int(std::max(0.f,(std::min(a.x,b.x)-m)*per_tile));
            const int to=int(std::min(float(cols_-1),(std::max(a.x,b.x)+m)*per_tile));
            for(int x=from;x<=to;++x){
                auto& c=columns[std::size_t(x)];
                c.key=mix(c.key,key);c.low=std::min(c.low,std::min(a.y,b.y));c.high=std::max(c.high,std::max(a.y,b.y));
            }
        };
        for(std::size_t i=1;i<p.size();++i)edge(p[i-1],p[i]);
        if(closed)edge(p.back(),p.front());
        for(int x=std::max(0,clip.left/tile_);x<cols_&&x*tile_<clip.right;++x){
            const auto& c=columns[std::size_t(x)];
            if(c.low>c.high)continue;
            const auto cell=tile_area(x,0);
            const Area part{cell.left,std::max(clip.top,int(std::floor(std::clamp(c.low-m,-1e6f,1e6f)))),
                            cell.right,std::min(clip.bottom,int(std::ceil(std::clamp(c.high+m,-1e6f,1e6f))))};
            if(!part.empty())add(part,c.key);
        }
    }
    int tile()const noexcept{return tile_;}
    Area tile_area(int x,int y)const noexcept{
        return {x*tile_,y*tile_,std::min(width_,(x+1)*tile_),std::min(height_,(y+1)*tile_)};
    }
    // All the commands that touch an area, as one fingerprint.
    Key fingerprint(const Area& a)const{
        Key h=mix(Key(7),Key(std::uint32_t(a.left))<<32|std::uint32_t(a.top));
        h=mix(h,Key(std::uint32_t(a.right))<<32|std::uint32_t(a.bottom));
        tiles(a,[&](std::size_t i,int,int){h=mix(h,next_[i]);});
        return h;
    }
    void forget(const Area& a){tiles(a,[&](std::size_t i,int,int){scene[i]=window[i]=0;});}
    void forget_all(){std::fill(scene.begin(),scene.end(),0);std::fill(window.begin(),window.end(),0);}
    // The surface now holds the current picture in those tiles.
    void accept(Held& held,const Area& a)const{tiles(a,[&](std::size_t i,int,int){held[i]=next_[i];});}
    // Few rectangles that cover every changed tile touched by `inside`.
    // `overhead` is the price, in pixels, of one more rectangle.
    std::vector<Area> changed(const Held& held,const Area& inside,std::int64_t overhead)const{
        std::vector<Area> out,open;
        if(!tile_||inside.empty())return out;
        const int y0=std::max(0,inside.top/tile_),y1=std::min(rows_,(inside.bottom+tile_-1)/tile_);
        const int x0=std::max(0,inside.left/tile_),x1=std::min(cols_,(inside.right+tile_-1)/tile_);
        for(int y=y0;y<y1;++y){
            std::vector<Area> runs;
            for(int x=x0;x<x1;++x){
                const auto i=std::size_t(y)*cols_+x;
                if(held[i]==next_[i])continue;
                const auto cell=tile_area(x,y);
                if(!runs.empty()&&runs.back().right==cell.left)runs.back().right=cell.right;
                else runs.push_back(cell);
            }
            // Extend the rectangles of the row above that have the same sides.
            std::vector<Area> kept;
            for(auto& r:open){
                const auto same=std::find_if(runs.begin(),runs.end(),[&](const Area& n){return n.left==r.left&&n.right==r.right;});
                if(same==runs.end())out.push_back(r);
                else{r.bottom=same->bottom;kept.push_back(r);runs.erase(same);}
            }
            open=std::move(kept);
            open.insert(open.end(),runs.begin(),runs.end());
        }
        out.insert(out.end(),open.begin(),open.end());
        // Join while a joint rectangle is cheaper than two separate ones.
        for(bool again=out.size()>1;again;){
            again=false;
            std::int64_t best=0;std::size_t a=0,b=0;
            for(std::size_t i=0;i<out.size();++i)for(std::size_t j=i+1;j<out.size();++j){
                const auto gain=out[i].size()+out[j].size()+overhead-out[i].join(out[j]).size();
                if(gain>best){best=gain;a=i;b=j;}
            }
            if(best>0){out[a]=out[a].join(out[b]);out.erase(out.begin()+std::ptrdiff_t(b));again=out.size()>1;}
        }
        return out;
    }
};
}
