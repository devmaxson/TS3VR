#pragma once
#include <algorithm>
#include <cmath>
#include <memory>
#include <vector>

namespace ts3vr {
// All coordinates are in the flat, unscaled material of a panel. A footprint
// never changes the anchor, texture coordinates or cylinder of that material.
struct PanelRegion {
    float left, bottom, right, top;
    bool operator==(const PanelRegion& b) const {
        return left==b.left && right==b.right && top==b.top && bottom==b.bottom;
    }
};
struct PanelPoint { float x,y; };
using PanelLoop=std::vector<PanelPoint>;

struct PanelContour {
    std::vector<PanelLoop> loops;
    float padding=0;
    struct Sample { bool inside=false; float squared=1.e20f; size_t loop=0; };
    Sample sample(float x,float y) const {
        Sample result;
        for(size_t n=0;n<loops.size();++n) {
            const auto& loop=loops[n];
            bool in=false;
            auto a=loop.back();
            for(auto b:loop) {
                if((a.y>y)!=(b.y>y) && x<a.x)in=!in;
                const float dx=x-std::clamp(x,std::min(a.x,b.x),std::max(a.x,b.x));
                const float dy=y-std::clamp(y,std::min(a.y,b.y),std::max(a.y,b.y));
                const float d=dx*dx+dy*dy;
                if(d<result.squared){result.squared=d;result.loop=n;}
                a=b;
            }
            result.inside|=in;
        }
        result.inside|=result.squared<1.e-14f;
        return result;
    }
};

// Rebuild only on a change of visible parts, never per eye, pose or scale.
// Coordinate compression preserves Stock pixel pitch. Emit only edges whose
// neighbour is empty. Follow the left turn at a diagonal touch so separate
// islands never acquire a fictitious bridge across empty space.
class PanelContourCache {
    std::vector<PanelRegion> pending,previous;
    std::shared_ptr<const PanelContour> current;
    bool overflow=false;
    static constexpr size_t limit=64;
    static std::vector<PanelLoop> trace(const std::vector<PanelRegion>& boxes) {
        std::vector<float> x,y;
        for(auto b:boxes) {
            x.push_back(b.left);x.push_back(b.right);
            y.push_back(b.bottom);y.push_back(b.top);
        }
        const auto reduce=[](auto& v){
            std::sort(v.begin(),v.end());
            // Coalesce sub-pixel seams without quantizing the layout.
            size_t count=0;
            for(float q:v)if(!count || q-v[count-1]>.0001f)v[count++]=q;
            v.resize(count);
        };
        reduce(x);reduce(y);
        const int stride=int(x.size())+2;
        const int dx[]={1,0,-1,0},dy[]={0,1,0,-1};
        const auto index=[stride](int i,int j){return (j+1)*stride+i+1;};
        std::vector<unsigned char> cells(stride*(y.size()+2)),edges(cells.size());
        const auto at=[](const auto& v,float q){
            const auto it=std::lower_bound(v.begin(),v.end(),q);
            const int i=int(it-v.begin());
            return i && q-v[i-1]<=.0001f ? i-1 : i;
        };
        for(auto b:boxes){
            const int l=at(x,b.left),r=at(x,b.right),lo=at(y,b.bottom),hi=at(y,b.top);
            for(int j=lo;j<hi;++j)for(int i=l;i<r;++i)cells[index(i,j)]=1;
        }
        for(int j=0;j<int(y.size())-1;++j)for(int i=0;i<int(x.size())-1;++i){
            if(!cells[index(i,j)])continue;
            if(!cells[index(i,j-1)])edges[index(i,j)]|=1;
            if(!cells[index(i+1,j)])edges[index(i+1,j)]|=2;
            if(!cells[index(i,j+1)])edges[index(i+1,j+1)]|=4;
            if(!cells[index(i-1,j)])edges[index(i,j+1)]|=8;
        }
        std::vector<PanelLoop> result;
        for(int j=0;j<int(y.size());++j)for(int i=0;i<int(x.size());++i){
            while(edges[index(i,j)]){
                int u=i,v=j,d=0;
                while(!(edges[index(u,v)]&(1<<d)))++d;
                PanelLoop loop;
                double area=0;
                do {
                    edges[index(u,v)]&=~(1<<d);
                    const int a=u+dx[d],b=v+dy[d];
                    area+=double(x[u])*y[b]-double(x[a])*y[v];
                    u=a;v=b;
                    if(u==i&&v==j)break;
                    const auto next=edges[index(u,v)];
                    if(!next)return {};
                    if(next&(1<<d))continue;
                    loop.push_back({x[u],y[v]});
                    d=(next&(1<<((d+1)%4)))?(d+1)%4:(d+3)%4;
                    if(!(next&(1<<d)))return {};
                } while(true);
                // Closed gutters between keys/buttons are not new handles.
                if(area>0 && loop.size()>=3) {
                    loop.push_back({x[i],y[j]});
                    result.push_back(std::move(loop));
                }
            }
        }
        return result;
    }
public:
    void begin(){pending.clear();overflow=false;}
    void include(float left,float bottom,float right,float top,float padding){
        if(!(left<right && bottom<top && std::isfinite(left+bottom+right+top)))return;
        if(pending.size()>=limit){overflow=true;return;}
        pending.push_back({left-padding,bottom-padding,right+padding,top+padding});
    }
    void box(float x,float y,float width,float height,float padding){
        include(x-width*.5f,y-height*.5f,x+width*.5f,y+height*.5f,padding);
    }
    std::shared_ptr<const PanelContour> finish(float padding) {
        if(overflow||pending.empty())return {};
        if(current&&padding==current->padding&&pending==previous)return current;
        auto shape=std::make_shared<PanelContour>();
        shape->padding=padding;
        shape->loops=trace(pending);
        if(shape->loops.empty())return {};
        previous=pending;
        return current=std::move(shape);
    }
};
} // namespace ts3vr
