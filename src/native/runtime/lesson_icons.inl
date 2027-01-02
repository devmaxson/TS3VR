// The art is part of the module, so the tutorial also works in a clean
// installation without a file lookup. Rows 0..4 share the same four columns
// (Touch, Index, Motion, Vive). Row 5 is Vive left / up / down.
namespace lesson_art {
enum class Cue { aim, squeeze, select, both, stick, left, up, down };
constexpr int tile_w=60,tile_h=78,atlas_w=4*tile_w,atlas_h=6*tile_h;

struct Sheet {
    // Retain pixels only, never a GDI+ object past GdiplusShutdown.
    std::array<ARGB,atlas_w*atlas_h> pixels{};
    bool ready=false;
    Sheet(){
        HMODULE module=nullptr;
        if(!GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS|GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,
                reinterpret_cast<LPCWSTR>(this),&module))return;
        const auto res=FindResourceW(module,L"TS3VR_CONTROLLERS",MAKEINTRESOURCEW(10));
        if(!res)return;
        const auto bytes=SizeofResource(module,res);
        const auto source=LockResource(LoadResource(module,res));
        if(!source || !bytes)return;
        IStream* stream=nullptr;
        if(FAILED(CreateStreamOnHGlobal(nullptr,TRUE,&stream)))return;
        ULONG written=0;
        if(SUCCEEDED(stream->Write(source,bytes,&written))&&written==bytes&&
                SUCCEEDED(stream->Seek({},STREAM_SEEK_SET,nullptr))){
            Bitmap image(stream);
            if(image.GetLastStatus()==Ok&&image.GetWidth()==atlas_w&&image.GetHeight()==atlas_h){
                Rect bounds(0,0,atlas_w,atlas_h);
                BitmapData data{};
                data.Scan0=pixels.data();
                data.Stride=atlas_w*4;
                data.PixelFormat=PixelFormat32bppARGB;
                if(image.LockBits(&bounds,ImageLockModeRead|ImageLockModeUserInputBuf,PixelFormat32bppARGB,&data)==Ok)
                    ready=image.UnlockBits(&data)==Ok;
            }
        }
        stream->Release();
        if(!ready)return;
        // Match the linear eye surface, including the translucent contour.
        for(auto& pixel:pixels){
            const Color s(pixel);
            pixel=(pixel&0xff000000u)|(live_ink(s.GetR(),s.GetG(),s.GetB()).GetValue()&0x00ffffffu);
        }
    }
};
Sheet& sheet(){
    static Sheet art;
    return art;
}

struct Painter {
    Graphics& g;
    Bitmap image{atlas_w,atlas_h,atlas_w*4,PixelFormat32bppARGB,
                 reinterpret_cast<BYTE*>(sheet().pixels.data())};
    const Color ink=live_ink(8,12,19);
    void controller(unsigned profile,float x,float y,Cue cue,bool mirror=false) {
        int col=int(profile),band=int(cue);
        if(cue>=Cue::left){
            if(profile==3){col=int(cue)-int(Cue::left);band=5;}
            else band=int(Cue::stick);
        }
        const auto saved=g.Save();
        g.TranslateTransform(x,y);
        if(mirror)g.ScaleTransform(-1,1);
        // One texel per card pixel. The gutters are transparent.
        g.SetInterpolationMode(InterpolationModeNearestNeighbor);
        g.SetPixelOffsetMode(PixelOffsetModeHalf);
        g.DrawImage(&image,Rect(-tile_w/2,-tile_h/2,tile_w,tile_h),
                    col*tile_w,band*tile_h,tile_w,tile_h,UnitPixel);
        g.Restore(saved);
    }
    // Compact, filled directional marks like the movement symbol to the
    // left of the original mouse. Orange is reserved for the active control.
    void mark(GraphicsPath& path) {
        // One closed contour for both the stem and the head. No bright
        // cross-seam at their junction, even after filtering in the eye.
        RectF bounds;
        path.GetBounds(&bounds);
        LinearGradientBrush fill(bounds,live_ink(65,72,81),ink,90.f);
        Pen edge(ink,2.4f);
        edge.SetLineJoin(LineJoinRound);
        g.FillPath(&fill,&path);
        g.DrawPath(&edge,&path);
    }
    void arrow(float x,float y,float length,float degrees,bool both=false) {
        const auto saved=g.Save();
        g.TranslateTransform(x,y);
        g.RotateTransform(degrees);
        const float h=.5f*length-1.f,base=both?4.f:-h;
        const PointF points[]={{base,-3.5f},{h-10,-3.5f},{h-11,-10},{h,0},
                               {h-11,10},{h-10,3.5f},{base,3.5f}};
        GraphicsPath path;
        path.AddPolygon(points,7);
        mark(path);
        if(both){
            g.RotateTransform(180);
            mark(path);
        }
        g.Restore(saved);
    }
    void turn(float x,bool reverse,bool both=false) {
        const auto saved=g.Save();
        g.TranslateTransform(x,0);
        if(reverse)g.RotateTransform(180);
        GraphicsPath path;
        path.AddBezier(-4.f,24.f,-25.f,17.f,-25.f,-17.f,-4.f,-24.f);
        const PointF head[]={{-4,-24},{-6,-30},{9,-25},{-1,-12},{-2,-18}};
        path.AddLines(head,5);
        path.AddBezier(-2.f,-18.f,-17.f,-12.f,-17.f,12.f,-2.f,18.f);
        if(both){
            const PointF tail[]={{-2,18},{-1,12},{9,25},{-6,30},{-4,24}};
            path.AddLines(tail,5);
        }else path.AddBezier(-2.f,18.f,3.f,20.f,1.f,26.f,-4.f,24.f);
        path.CloseFigure();
        mark(path);
        g.Restore(saved);
    }
    // Position the little arrow next to the illuminated stick or trackpad.
    // These are anchors on the approved 60 by 78 tiles, not screen positions.
    void direction(float center,unsigned profile,Cue direction,unsigned phase=0){
        controller(profile,center,0,direction);
        constexpr float side[]={23,30,26,23}, top[]={-27,-27,-21,-14};
        const auto saved=g.Save();
        const bool left=direction==Cue::left;
        const float pulse=left?float(std::min(phase%8,8-phase%8)):0;
        g.TranslateTransform(center+side[profile]+(left?8-pulse:0),top[profile]+(left?3:0));
        g.ScaleTransform(.65f,.65f);
        arrow(0,0,36,left?180.f:direction==Cue::down?90.f:-90.f);
        g.Restore(saved);
    }
    void sofa(float x){
        const auto saved=g.Save();
        g.TranslateTransform(x,0);
        const auto navy=live_ink(23,48,85);
        Pen edge(navy,2.4f);
        edge.SetLineJoin(LineJoinRound);
        const auto cushion=[&](float x,float y,float w,float h,Color base){
            GraphicsPath path;
            path.AddArc(x,y,9.f,9.f,180.f,90.f);
            path.AddArc(x+w-9,y,9.f,9.f,270.f,90.f);
            path.AddArc(x+w-9,y+h-9,9.f,9.f,0.f,90.f);
            path.AddArc(x,y+h-9,9.f,9.f,90.f,90.f);
            path.CloseFigure();
            LinearGradientBrush fill(PointF(0,y-1),PointF(0,y+h+1),live_ink(215,242,255),base);
            g.FillPath(&fill,&path);g.DrawPath(&edge,&path);
        };
        SolidBrush feet(navy);
        for(int pos:{-25,18})g.FillRectangle(&feet,pos,12,7,6);
        for(int pos:{-24,0})cushion(float(pos),-18,24,22,live_ink(116,166,224));
        cushion(-25,-3,50,16,live_ink(76,132,205));
        for(int pos:{-30,20})cushion(float(pos),-8,10,21,live_ink(71,125,198));
        g.Restore(saved);
    }
    enum class Target { point, expand, mood };
    void aim(float x,unsigned profile,Target kind=Target::point) {
        // Horizontal distance to the near silhouette along the pointing
        // line at icon scale (Touch, Index, Motion, Vive respectively).
        constexpr float inset[]={21,23,14,9};
        constexpr float radius=10, dx=78, dy=26;
        const float start=(kind==Target::point?radius:16.f)/std::hypot(dx,dy),end=1-inset[profile]/dx;
        Pen ring(ink,3.f);
        SolidBrush dot(ink);
        const auto state=g.Save();
        g.TranslateTransform(x-dx,kind==Target::point?-dy:2-dy);
        if(kind==Target::point){
            g.DrawEllipse(&ring,-radius,-radius,2*radius,2*radius);
            g.FillEllipse(&dot,-4,-4,8,8);
        }else if(kind==Target::expand){
            LinearGradientBrush button(PointF(0,-15),PointF(0,15),live_ink(175,223,251),live_ink(41,88,157));
            g.FillEllipse(&button,-13,-13,26,26);g.DrawEllipse(&ring,-13,-13,26,26);
            const PointF tri[]={{-4,-7},{7,0},{-4,7}};
            SolidBrush white(live_ink(245,253,255));g.FillPolygon(&white,tri,3);
        }else{
            LinearGradientBrush face(PointF(0,-15),PointF(0,15),live_ink(202,249,117),live_ink(101,192,50));
            g.FillEllipse(&face,-13,-13,26,26);g.DrawEllipse(&ring,-13,-13,26,26);
            g.FillEllipse(&dot,-6,-6,4,5);g.FillEllipse(&dot,2,-6,4,5);
            g.DrawArc(&ring,-7,-6,14,13,20,140);
        }
        g.Restore(state);
        for(int i=1;i<=4;++i){
            const float t=start+(end-start)*i/5;
            g.FillEllipse(&dot,x-dx*(1-t)-2.25f,-dy*(1-t)-2.25f,4.5f,4.5f);
        }
    }

    // Small neutral windows illustrate the rim, independent of the current
    // panel content. Match the grip feedback colours in the stereo renderer.
    enum class Panel { free, locked, released, stretch, curved };
    void panel(float x,Panel type){
        const bool bend=type==Panel::curved;
        const bool lock=type==Panel::locked, release=type==Panel::released;
        const bool latch=lock||release;
        constexpr float h=25.f,w=38.f;
        const auto saved=g.Save();
        g.TranslateTransform(x,0);
        GraphicsPath outline;
        // Both ends curl down towards the viewer, in the direction of the arrows.
        if(bend){
            outline.AddBezier(-w,-15.f,-21.f,-33.f,21.f,-33.f,w,-15.f);
            outline.AddLine(w,-15.f,w,25.f);
            outline.AddBezier(w,25.f,21.f,7.f,-21.f,7.f,-w,25.f);
        }else{
            outline.AddArc(-w,-h,13.f,13.f,180.f,90.f);
            outline.AddArc(w-13,-h,13.f,13.f,270.f,90.f);
            outline.AddArc(w-13,h-13,13.f,13.f,0.f,90.f);
            outline.AddArc(-w,h-13,13.f,13.f,90.f,90.f);
        }
        outline.CloseFigure();
        const auto navy=live_ink(26,52,98);
        // Cover the curved extrema as well. GDI+ otherwise repeats the sky at the edge.
        const float span=bend?32.f:h+1;
        LinearGradientBrush sky(PointF(0,-span),PointF(0,span),live_ink(204,239,255),live_ink(79,127,205));
        g.FillPath(&sky,&outline);
        Pen frame(navy,6.f);
        frame.SetLineJoin(LineJoinRound);
        g.DrawPath(&frame,&outline);
        Pen rim(lock?live_ink(255,208,90):release?live_ink(57,248,118):live_ink(248,254,255),2.5f);
        rim.SetLineJoin(LineJoinRound);
        g.DrawPath(&rim,&outline);
        if(latch){
            // Distinguish the two states even when the rim colour is hard to see.
            if(release)g.TranslateTransform(-3,0);
            g.ScaleTransform(.82f,.82f);
            Pen shackle(navy,5.f);
            shackle.SetStartCap(LineCapRound);shackle.SetEndCap(LineCapRound);
            const float dx=release?14.f:0.f;
            g.DrawArc(&shackle,dx-7,-14.f,14.f,15.f,180.f,180.f);
            g.DrawLine(&shackle,dx-7,-7.f,dx-7,1.f);
            g.DrawLine(&shackle,dx+7,-7.f,dx+7,release?-4.f:1.f);
            SolidBrush metal(navy),key(live_ink(224,246,255));
            g.FillRectangle(&metal,-13,-2,26,17);
            g.FillEllipse(&key,-3,1,6,6);
            g.FillRectangle(&key,-1,6,2,5);
        }else if(type==Panel::stretch){
            arrow(0,0,52,0,true);
        }else if(bend){
            // Two ends moving toward the viewer, not a second thumbstick.
            arrow(-21,-2,24,112);
            arrow(21,-2,24,68);
        }else {
            Pen glint(live_ink(225,246,255),3.f);
            g.DrawLine(&glint,-30,-15,30,-15);
        }
        g.Restore(saved);
    }
    void aim_hand(float center,unsigned profile,Cue cue,Target kind=Target::point){
        aim(center,profile,kind);
        controller(profile,center,0,cue);
    }
};
} // namespace lesson_art

// The existing VR paragraph delimiters pair optional advice with its own
// drawing. These are parts of one card. They never advance the game tutorial.
enum class LessonCue { action, pages, pin, detach, window, stretch, bend };
constexpr float lesson_diagram_height=124;
constexpr float lesson_diagram_bottom=73;
constexpr float lesson_between=98;
constexpr bool lesson_wide_diagram(unsigned gesture) {
    return gesture==14||gesture==2||gesture==4||gesture==5||gesture==8||gesture==11;
}
constexpr float lesson_diagram_y_offset(unsigned gesture) {
    // Reserve Next's row for wider illustrations even before Next appears.
    return lesson_wide_diagram(gesture)?126.f:lesson_diagram_bottom;
}
constexpr float lesson_diagram_y_offset(const IntroCard& c) {
    return c.exercise!=ts3vr::LessonExercise::none && c.next?126.f:lesson_diagram_y_offset(c.gesture);
}
bool has_lesson_diagram(const IntroCard& c) {
    // The catalog selection remains available with only the right profile.
    return c.profile<4 && ((c.gesture>=1 && c.gesture<=17)||(c.gesture>=20&&c.gesture<=24)) &&
           (!lesson_uses_both_hands(c.gesture)||c.gesture==17||c.left_profile<4) && lesson_art::sheet().ready;
}

struct LessonLayout {
    struct Part {
        std::wstring text;
        LessonCue cue=LessonCue::action;
        float height=0;
    };
    std::array<Part,3> rows{};
    unsigned count=1;
    float px=23,height=0;
    bool diagram=false;
};
template<class Measure>
LessonLayout layout_lesson(const IntroCard& c,float start,float limit,Measure measure){
    LessonLayout result;
    result.diagram=has_lesson_diagram(c);
    auto& rows=result.rows;
    const auto first=c.body.find(L'~');
    const auto second=first==std::wstring::npos?first:c.body.find(L'~',first+1);
    const bool paired=c.gesture==17 && c.left_profile<4 && second!=std::wstring::npos;
    const bool split=c.gesture==14 || c.gesture==23 || c.gesture==7 || c.gesture==15 || c.gesture==16 || paired;
    if(result.diagram && split && first>0 && first!=std::wstring::npos &&
       first+1<c.body.size() && (!paired || (second>first+1 && second+1<c.body.size()))){
        rows[0].text=lesson_display_text(c.body.substr(0,first));
        rows[1].text=lesson_display_text(c.body.substr(first+1,paired?second-first-1:std::wstring::npos));
        result.count=2;
        if(c.gesture==7)rows[1].cue=LessonCue::pin;
        if(c.gesture==15 || c.gesture==23)rows[0].cue=LessonCue::pages;
        if(c.gesture==14)rows[1].cue=LessonCue::window;
        if(c.gesture==16)rows[1].cue=LessonCue::detach;
        if(paired){
            rows[1].cue=LessonCue::stretch;
            rows[2].text=lesson_display_text(c.body.substr(second+1));
            rows[2].cue=LessonCue::bend;
            result.count=3;
        }
    }else rows[0].text=lesson_display_text(c.body);
    using E=ts3vr::LessonExercise;
    switch(c.exercise){
    case E::pin:case E::unpin:rows[0].cue=LessonCue::pin;break;
    case E::detach:case E::dock:rows[0].cue=LessonCue::detach;break;
    case E::stretch:rows[0].cue=LessonCue::stretch;break;
    case E::bend:rows[0].cue=LessonCue::bend;break;
    case E::moveWindow:rows[0].cue=LessonCue::window;break;
    case E::hideTags:case E::showTags:case E::findNeeds:case E::chooseNeeds:case E::openNeeds:case E::closeNeeds:
        rows[0].cue=LessonCue::pages;break;
    default:break;
    }
    const float bottom=result.diagram?lesson_diagram_height+lesson_diagram_y_offset(c)-lesson_diagram_bottom:c.next?112.f:58.f;
    for(;;){
        result.height=start+bottom+(result.count-1)*lesson_between;
        for(unsigned i=0;i<result.count;++i){
            auto& part=rows[i];
            part.height=measure(part.text,result.px);
            result.height+=part.height;
        }
        if(result.height<=limit || result.px<=16)break;
        --result.px;
    }
    return result;
}

// Every illustration has the same horizontal centre whether Next is drawn
// or not. Wider gestures keep the entire button row free below them.
constexpr int lesson_diagram_offset(const IntroCard& c,LessonCue cue=LessonCue::action){
    if(c.exercise==ts3vr::LessonExercise::rotate || c.exercise==ts3vr::LessonExercise::openMood ||
       c.exercise==ts3vr::LessonExercise::readMood)return 251-154;
    if(c.exercise==ts3vr::LessonExercise::pickup||c.exercise==ts3vr::LessonExercise::place)return 251-122;
    if(cue==LessonCue::pages)return 251-154;
    if(cue!=LessonCue::action)return 251-154;
    const int anchor=251;
    switch(c.gesture){
    case 1:return anchor-122;
    case 2:case 4:return anchor-159;
    case 3:case 6:case 7:case 10:case 12:case 14:case 15:case 16:case 17:case 21:case 23:return anchor-122;
    case 9:return anchor-126;
    case 13:return anchor-154;
    default:return anchor-154;
    }
}

void draw_lesson_diagram(Graphics& g,const IntroCard& c,float y,LessonCue cue=LessonCue::action) {
    if(!has_lesson_diagram(c))return;
    using lesson_art::Cue;
    using Panel=lesson_art::Painter::Panel;
    const auto saved=g.Save();
    g.TranslateTransform(float(lesson_diagram_offset(c,cue)),y);
    lesson_art::Painter art{g};
    const auto right=[&](float x,Cue key){art.controller(c.profile,x,0,key);};
    const auto pair=[&](float l,float r,Cue key=Cue::squeeze){
        art.controller(c.left_profile,l,0,Cue::squeeze,true);
        right(r,key);
    };
    switch(cue){
    case LessonCue::pin:
        if(c.exercise==ts3vr::LessonExercise::pin||c.exercise==ts3vr::LessonExercise::unpin){
            right(101,Cue::both);
            art.panel(202,c.exercise==ts3vr::LessonExercise::pin?Panel::locked:Panel::released);
            break;
        }
        art.panel(58,Panel::locked);
        right(154,Cue::both);
        art.panel(250,Panel::released);
        break;
    case LessonCue::window:
        right(58,Cue::squeeze);
        art.arrow(144,0,56,0,true);
        art.panel(238,Panel::free);
        break;
    case LessonCue::detach:
        art.panel(70,Panel::free);
        if(c.exercise==ts3vr::LessonExercise::dock)art.arrow(164,0,62,180);
        else if(c.exercise==ts3vr::LessonExercise::detach)art.arrow(164,0,62,0);
        else art.arrow(164,0,62,0,true);
        right(254,Cue::squeeze);
        break;
    case LessonCue::pages:
        if(c.exercise==ts3vr::LessonExercise::chooseNeeds){
            right(154,Cue::stick);
            const auto pose=g.Save();
            g.TranslateTransform(184.f,c.profile==3?-18.f:-28.f);
            g.ScaleTransform(.7f,.7f);art.arrow(0,0,48,0,true);
            g.Restore(pose);break;
        }
        art.direction(154,c.profile,(c.gesture==23||c.exercise==ts3vr::LessonExercise::closeNeeds)?Cue::down:Cue::up);
        break;
    case LessonCue::stretch:case LessonCue::bend:
        if(c.left_profile<4){
            const bool bend=cue==LessonCue::bend;
            art.panel(154,bend?Panel::curved:Panel::stretch);
            // Both grips stay down. Either trigger can start the bend.
            pair(72,236,bend?Cue::both:Cue::squeeze);
        }
        break;
    case LessonCue::action:
        using E=ts3vr::LessonExercise;
        if(c.exercise==E::inspectWish){art.aim_hand(156,c.profile,Cue::aim);break;}
        if(c.exercise==E::pickup || c.exercise==E::place){
            art.aim_hand(156,c.profile,Cue::select);break;
        }
        if(c.exercise==E::rotate){art.turn(94,false,true);right(154,Cue::aim);break;}
        if(c.exercise==E::openMood||c.exercise==E::readMood){
            const bool open=c.exercise==E::openMood;
            using Target=lesson_art::Painter::Target;
            art.aim_hand(188,c.profile,open?Cue::select:Cue::aim,open?Target::expand:Target::mood);
            break;
        }
        switch(c.gesture){
        case 24:
            art.direction(154,c.profile,Cue::down);
            break;
        case 20:
            art.arrow(113,0,54,-90);
            right(189,Cue::squeeze);
            break;
        case 1:
            art.arrow(92,0,50,0,true);
            right(154,Cue::squeeze);
            break;
        case 2:case 4:
            pair(126,192);
            art.turn(77,false);
            art.turn(241,true);
            break;
        case 5:case 22:
            pair(92,216);
            if(c.exercise==E::zoomOut||c.gesture==22){
                art.arrow(137,0,26,0);
                art.arrow(171,0,26,180);
            }else art.arrow(154,0,48,0,true);
            break;
        case 7:case 12:
            art.aim_hand(156,c.profile,Cue::aim);
            break;
        case 8:
            art.sofa(61);
            art.arrow(121,0,37,0);
            art.aim_hand(248,c.profile,Cue::select);
            break;
        case 11:
            art.aim_hand(99,c.profile,Cue::select,lesson_art::Painter::Target::expand);
            art.arrow(154,0,30,0);
            art.aim_hand(270,c.profile,Cue::aim,lesson_art::Painter::Target::mood);
            break;
        case 9:
            art.turn(94,false,true);
            right(154,Cue::select);
            break;
        case 13:{
            art.direction(154,c.profile,Cue::left,c.phase);
            break;
        }
        case 3:case 6:case 10:case 14:case 15:case 16:case 17:case 21:case 23:
            art.aim_hand(156,c.profile,Cue::select);
            break;
        }
        break;
    }
    g.Restore(saved);
}
