#pragma once
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <vector>
namespace ts3vr {
// Only the confirmed, visible CAS family page owns the full photo and
// footer as one surface. Never enlarge a normal category or a pet palette.
inline constexpr bool cas_photo_layout(bool family_page,float width,float height){
    return family_page && width>0 && height>0 && width>height;
}
inline constexpr float cas_photo_width=.82f;
inline constexpr float cas_photo_depth=.74f;
struct StockUiPiece {float left=0,top=0,right=0,bottom=0;};
// A notification's sliding page and its fixed tab can share a batch.
// Intersect each primitive with the viewport before merging the bounds:
// the page may be entirely offscreen while the tab is still clickable.
struct NotificationInk {
    StockUiPiece area{};
    bool visible=false;
    void include(StockUiPiece part,float width,float height){
        part.left=std::max(0.f,part.left);part.top=std::max(0.f,part.top);
        part.right=std::min(width,part.right);part.bottom=std::min(height,part.bottom);
        if(!(part.right>part.left && part.bottom>part.top))return;
        if(!visible){area=part;visible=true;return;}
        area.left=std::min(area.left,part.left);area.top=std::min(area.top,part.top);
        area.right=std::max(area.right,part.right);area.bottom=std::max(area.bottom,part.bottom);
    }
};
// The CAS page and palette can reserve space far beyond their artwork.
// Accumulate a bounded silhouette while the renderer already has Stock's
// owned vertices. Do not fetch a texture or walk the UI again on every frame.
struct StockDrawBands {
    static constexpr unsigned count=64;
    std::array<StockUiPiece,count> bands{};
    uint64_t frame=0;
    uint32_t owner=0;
    void include(uint64_t stamp,uint32_t window,float viewport,StockUiPiece box) {
        if(!(box.right>box.left && box.bottom>box.top && std::isfinite(box.left+box.top+box.right+box.bottom)
             && viewport>0 && box.top<viewport && box.bottom>0))return;
        if(stamp!=frame || window!=owner){bands={};frame=stamp;owner=window;}
        const float pitch=viewport/count;
        const unsigned first=std::min(count-1,unsigned(std::max(0.f,box.top)/pitch));
        const unsigned last=std::min(count-1,unsigned(std::min(viewport,box.bottom)/pitch));
        for(unsigned j=first;j<=last;++j){
            auto& line=bands[j];
            const float top=std::max(box.top,pitch*j),bottom=std::min(box.bottom,pitch*(j+1));
            if(top>=bottom)continue;
            if(line.bottom<=line.top)line={box.left,top,box.right,bottom};
            else line={std::min(line.left,box.left),std::min(line.top,top),
                       std::max(line.right,box.right),std::max(line.bottom,bottom)};
        }
    }
    template<class Emit> bool visit(uint64_t stamp,uint32_t window,StockUiPiece clip,Emit emit) const {
        if(!owner || stamp!=frame || window!=owner)return false;
        // A text-only or incomplete receipt cannot replace the native roots.
        StockUiPiece bounds{clip.right,clip.bottom,clip.left,clip.top};
        for(auto b:bands)if(b.bottom>b.top){
            bounds.left=std::min(bounds.left,b.left);bounds.top=std::min(bounds.top,b.top);
            bounds.right=std::max(bounds.right,b.right);bounds.bottom=std::max(bounds.bottom,b.bottom);
        }
        if(std::min(clip.right,bounds.right)-std::max(clip.left,bounds.left)<.3f*(clip.right-clip.left) ||
           std::min(clip.bottom,bounds.bottom)-std::max(clip.top,bounds.top)<.3f*(clip.bottom-clip.top))return false;
        StockUiPiece run{};
        for(auto b:bands){
            b.left=std::max(clip.left,std::floor(b.left));b.right=std::min(clip.right,std::ceil(b.right));
            b.top=std::max(clip.top,std::floor(b.top));b.bottom=std::min(clip.bottom,std::ceil(b.bottom));
            if(b.bottom<=b.top || b.right<=b.left)continue;
            if(run.bottom>run.top){
                if(b.top<=run.bottom+2 && std::abs(b.left-run.left)<=6 && std::abs(b.right-run.right)<=6){
                    run.left=std::min(b.left,run.left);run.right=std::max(b.right,run.right);
                    run.bottom=b.bottom;continue;
                }
                emit(run);
            }
            run=b;
        }
        if(run.bottom<=run.top)return false;
        emit(run);return true;
    }
};

// Preserve silhouettes of native roots while doing the existing bounded
// walk. A contained widget adds no geometry. On overflow, never leave a
// functioning control outside a partial clip.
template<size_t N> inline void stock_ui_collect_part(std::array<StockUiPiece,N>& out,
        unsigned& count,StockUiPiece part) {
    if(count>N)return;
    const auto contains=[](StockUiPiece a,StockUiPiece b) {
        return a.left<=b.left && a.top<=b.top && a.right>=b.right && a.bottom>=b.bottom;
    };
    for(unsigned i=0;i<count;){
        if(contains(out[i],part))return;
        if(contains(part,out[i]))out[i]=out[--count];
        else ++i;
    }
    if(count<N)out[count]=part;
    ++count;
}
// The alternate wall indicator is a sibling of the Puck button in some
// layouts. It is already present on the hand. A connected catalog, lot
// value, preview or expand control must never be clipped to subtract it.
inline bool stock_ui_wall_inset(StockUiPiece p,StockUiPiece wall){
    return p.right>p.left && p.bottom>p.top && p.left>wall.left && p.top>wall.top &&
        p.right<wall.right && p.bottom<wall.bottom &&
        (p.right-p.left)<.8f*(wall.right-wall.left) &&
        (p.bottom-p.top)<.8f*(wall.bottom-wall.top);
}
inline std::vector<StockUiPiece> stock_ui_connected_pieces(std::vector<StockUiPiece> pieces){
    // Keep complete overlapping native functional windows together. A remote
    // lot-value/preview window must not turn their union into a whole desktop.
    for(size_t a=0;a<pieces.size();++a)for(size_t b=a+1;b<pieces.size();){auto& x=pieces[a];const auto y=pieces[b];
        if(x.left<=y.right+4&&x.right+4>=y.left&&x.top<=y.bottom+4&&x.bottom+4>=y.top){
            x={std::min(x.left,y.left),std::min(x.top,y.top),std::max(x.right,y.right),std::max(x.bottom,y.bottom)};
            pieces.erase(pieces.begin()+b);a=size_t(-1);break;
        }else ++b;}
    std::sort(pieces.begin(),pieces.end(),[](const auto& a,const auto& b){return (a.right-a.left)*(a.bottom-a.top)>(b.right-b.left)*(b.bottom-b.top);});return pieces;
}
struct StockUiPackedPiece {StockUiPiece source;float x=0,y=0,width=0,height=0;};
struct StockUiPackedLayout {float width=0,height=0;std::vector<StockUiPackedPiece> pieces;};
inline StockUiPackedLayout stock_ui_pack_pieces(const std::vector<StockUiPiece>& pieces,float retained_ratio=0){
    StockUiPackedLayout result;if(pieces.empty())return result;
    float w=0,h=0;for(const auto& p:pieces){w=std::max(w,p.right-p.left);h+=p.bottom-p.top;}
    const float gap=.008f,padding=.012f;
    const float ratio=retained_ratio>0?retained_ratio:std::max(0.f,std::min({1.f/850.f,1.176f/std::max(1.f,w),(.696f-gap*(pieces.size()-1))/std::max(1.f,h)}));
    result.width=w*ratio+padding*2;result.height=h*ratio+gap*(pieces.size()-1)+padding*2;
    float bottom=-result.height*.5f+padding;
    for(const auto& p:pieces){const float width=(p.right-p.left)*ratio,height=(p.bottom-p.top)*ratio;
        result.pieces.push_back({p,-w*ratio*.5f+width*.5f,bottom+height*.5f,width,height});bottom+=height+gap;}
    return result;
}
}
