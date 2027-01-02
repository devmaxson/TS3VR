#include "../src/native/runtime/openxr_session.h"
#include "../src/native/runtime/scoped_camera_interest.h"
#include "../src/native/runtime/eye_tree_fade_config.h"
#include "../src/native/runtime/audio_camera_context.h"
#include "../src/native/runtime/initial_stock_anchor.h"
#include "../src/native/runtime/eye_near_clip.h"
#include "../src/native/runtime/scoped_eye_device_state.h"
#include "hand_ui_presentation.h"
#include "../src/native/runtime/lesson_context.h"
#include "hand_ui_calibration.h"
#include "hand_ui_geometry.h"
#include "ui_transparency.h"
#include "hand_panel_interaction.h"
#include "controller_input_adapter.h"
#include "vr_text_keyboard.h"
#include "stock_hand_mesh.h"
#include "stock_personal_layout.h"
#include "stock_owned_draw_geometry.h"
#include "god_navigation.h"
#include "vr_settings.h"
#include "cas_grab_navigation.h"
#include "spatial_pie_geometry.h"
#include "god_native_pick.h"
#include "pick_submission_receipts.h"
#include "world_ray_publication.h"
#include "god_menu.h"
#include "controller_pose_filter.h"
#include "scale_hud_pose.h"
#include "ui_buffer_upload.h"
#include "native_world_resolution.h"
#include "readable_utf16.h"
#include "owned_stock_readability.h"
#include "stock_dxt_rows.h"
#include "fresh_memory_query_hints.h"
#include "stock_world_render_eligibility.h"
#include "frame_samples.h"
#include "personal_copy_state.h"
#include "owned_vtable_hook.h"
#include <fstream>
#include <initializer_list>
#include <windows.h>
#include <gdiplus.h>
#include <iostream>
#include <limits>
#include <stdexcept>
#include <thread>
#include <cstring>

#define CHECK(x) do { if(!(x))throw std::runtime_error(std::to_string(__LINE__)+": "+#x); } while(false)
#include "stock_dxt_rows_cases.inl"
#include "sim_grip_cases.inl"

// Check the production paths at their final card coordinates. No device,
// game assets or installed fonts are required for these drawings.
namespace lesson_diagram_tests {
using ts3vr::lesson_display_text;
using namespace Gdiplus;
using ts3vr::IntroCard;
using ts3vr::lesson_uses_both_hands;
Color live_ink(BYTE r,BYTE g,BYTE b){return Color(255,r,g,b);}
#include "lesson_icons.inl"

void check_diagrams(){
    {
        using E=ts3vr::LessonExercise;
        ts3vr::LessonPractice state;
        ts3vr::LessonPracticeSample s{};
        s.rendered=s.art=s.controller=s.stick=s.canBrowse=true;
        const auto read=[&](unsigned step,const wchar_t* body,E exercise,const wchar_t* line){
            s.now+=20;
            IntroCard card{L"",body,true,0,step,0,0,0};
            state.update(card,s);
            CHECK(card.exercise==exercise && card.body==line);
            CHECK(card.body.find(L'~')==std::wstring::npos);
            state.drawn=true;
            auto layout=layout_lesson(card,50,768,[](const std::wstring&,float){return 34.f;});
            CHECK(layout.count==1 && layout.rows[0].text==line);
            return card;
        };
        auto heading=read(5,L"Stuck?~Out~In",E::zoomOut,L"Out");
        CHECK(!heading.next && heading.title==L"Stuck?");
        CHECK(!state.cameraMotion(state.current,5));
        CHECK(!state.cameraMotion(state.current,-5));
        state.enter(E::zoomIn,s);
        CHECK(!state.cameraMotion(state.current,5));
        CHECK(state.cameraMotion(state.current,-5));
        CHECK(read(5,L"Stuck?~Out~In",E::zoomIn,L"In").title.empty());
        s.atLimit=true;s.world++;
        read(5,L"Stuck?~Out~In",E::zoomIn,L"In");
        read(4,L"Turn",E::none,L"Turn");
        read(5,L"Legacy",E::none,L"Legacy");
        CHECK(ts3vr::contextual_lesson(5,L"Zoom",L"Stuck?~Out~In")==L"Stuck?~Out~In");
        read(22,L"Overview",E::none,L"Overview");
        CHECK(!read(23,L"Hide~Restore~Portrait",E::hideTags,L"Hide").next);
        ++s.skip;
        read(23,L"Hide~Restore~Portrait",E::hideTags,L"Hide");
        ++s.tags;
        read(23,L"Hide~Restore~Portrait",E::showTags,L"Restore");
        read(23,L"Hide~Restore~Portrait",E::showTags,L"Restore");
        ++s.tags;
        read(23,L"Hide~Restore~Portrait",E::none,L"Portrait");
        read(16,L"Play~Off~On",E::detach,L"Off");
        s.wrist=true;s.detached=true;
        read(16,L"Play~Off~On",E::dock,L"On");
        s.detached=false;
        read(16,L"Play~Off~On",E::none,L"Play");
        read(6,L"Inspect~Promise",E::inspectWish,L"Inspect");
        s.wish=true;read(6,L"Inspect~Promise",E::inspectWish,L"Inspect");
        s.now+=350;read(6,L"Inspect~Promise",E::none,L"Promise");
        read(7,L"Wish~Pin~Unpin",E::none,L"Wish");
        s.rendered=false;
        read(0,L"",E::none,L"");
        s.rendered=true;
        CHECK(read(0,L"Buy",E::pin,L"Pin").next);
        s.message=s.pinned=true;
        read(0,L"Buy",E::unpin,L"Unpin");
        s.pinned=false;
        read(0,L"Buy",E::none,L"Buy");
        s.message=false;
        read(7,L"Wish~Pin~Unpin",E::none,L"Wish");
        read(0,L"Buy",E::pin,L"Pin");
        ++s.skip;
        read(0,L"Buy",E::none,L"Buy");
        read(17,L"Choose~Scale~Curve",E::stretch,L"Scale");
        s.moving=s.paired=s.catalog=true;
        read(17,L"Choose~Scale~Curve",E::stretch,L"Scale");
        s.scale=1.1f;
        read(17,L"Choose~Scale~Curve",E::bend,L"Curve");
        read(17,L"Choose~Scale~Curve",E::bend,L"Curve");
        s.curve=.25f;
        read(17,L"Choose~Scale~Curve",E::none,L"Choose");
        read(14,L"Place~Window",E::moveWindow,L"Window");
        read(14,L"Place~Window",E::moveWindow,L"Window");
        s.x=.08f;
        read(14,L"Place~Window",E::none,L"Place");
        read(8,L"Pick~Move",E::pickup,L"Pick");
        s.holding=true;
        read(8,L"Pick~Move",E::place,L"Move");
        s.holding=false;
        read(9,L"Pick~Turn~Down",E::pickup,L"Pick");
        s.holding=true;
        read(9,L"Pick~Turn~Down",E::rotate,L"Turn");
        s.turned=true;
        read(9,L"Pick~Turn~Down",E::place,L"Down");
        s.holding=false;
        read(9,L"Pick~Turn~Down",E::pickup,L"Pick");
        const auto* sit=L"Needs~Side~Open~Close~Couch~Sit";
        read(15,sit,E::findNeeds,L"Needs");
        s.categories=true;
        read(15,sit,E::chooseNeeds,L"Side");
        s.needsSelected=true;
        read(15,sit,E::openNeeds,L"Open");
        s.categories=false;s.detail=true;
        read(15,sit,E::closeNeeds,L"Close");
        s.detail=false;s.categories=true;
        read(15,sit,E::closeNeeds,L"Close");
        s.categories=false;
        read(15,sit,E::none,L"Couch");
        s.pie=true;read(15,sit,E::none,L"Sit");
        s.pie=false;read(15,sit,E::none,L"Couch");
        read(11,L"Drawer~Moodlet",E::openMood,L"Drawer");
        s.drawer=true;
        read(11,L"Drawer~Moodlet",E::readMood,L"Moodlet");
        s.drawer=false;
        read(11,L"Drawer~Moodlet",E::openMood,L"Drawer");
        s.art=false;
        read(7,L"Wish~Pin~Unpin",E::none,L"Wish");
        read(0,L"Buy",E::none,L"Buy");
        read(16,L"Play~Off~On",E::none,L"Play");
        read(23,L"Tags~Portrait",E::hideTags,L"Tags");
        s.world++;s.controller=false;s.stick=false;
        read(23,L"Tags~Portrait",E::none,L"Portrait");
        read(15,sit,E::none,L"Couch");
    }

    // The catalog must remain a single hit target, even while the inactive
    // tools, tabs and sorts are painted darker. Verify exact pixel coverage.
    for(const int height:{768,1080})for(const bool choosing:{true,false}){
        const int base=height-187;
        const RECT tools{182,height-155,332,height+1};
        const int width=choosing?730:1718;
        std::vector<unsigned char> map(width*187);
        const auto paint=[&](float l,float t,float r,float b,bool dim){
            for(int y=int(t);y<int(b);y++)for(int x=int(l);x<int(r);x++){
                auto& prior=map.at((y-base)*width+x-182);
                CHECK(!prior);
                prior=dim?1:2;
            }
        };
        CHECK(!ts3vr::lesson_catalog_regions(182,base,182+width,height,{},choosing,182,182+width,paint));
        CHECK(ts3vr::lesson_catalog_regions(182,base,182+width,height,tools,choosing,182,182+width,paint));
        CHECK(std::find(map.begin(),map.end(),0)==map.end());
        const auto at=[&](int x,int y){return map.at((187-y)*width+x-182);};
        CHECK(at(222,87)==1 && at(556,45)==2 && at(523,170)==2);
        CHECK(at(394,170)==(choosing?1:2) && at(349,81)==(choosing?1:2));
        const auto flat=map;
        for(int extension:{0,267})for(int slices:{2,17,43,128}){
            float extra=0;
            std::fill(map.begin(),map.end(),0);
            for(int i=0;i<slices;i++){
                const float a=182+float(width*i)/slices,b=182+float(width*(i+1))/slices;
                const auto check_strip=[&](float l,float t,float r,float lower,bool dim){
                    CHECK(l>=a && r<=b && r>l);
                    if(t<base){
                        CHECK(t==base-extension && lower==base && !dim);
                        extra+=(r-l)*(lower-t);
                    }else paint(l,t,r,lower,dim);
                };
                CHECK(ts3vr::lesson_catalog_regions(182,base-extension,182+width,height,tools,choosing,a,b,check_strip));
            }
            CHECK(map==flat);
            CHECK(std::abs(extra-width*extension)<1.f);
        }
    }
    ULONG_PTR token{};
    GdiplusStartupInput input;
    CHECK(GdiplusStartup(&token,&input,nullptr)==Ok);
    struct Stop { ULONG_PTR token; ~Stop(){GdiplusShutdown(token);} } stop{token};
    constexpr int w=512,h=int(lesson_diagram_height),cy=h-int(lesson_diagram_bottom);
    std::vector<ARGB> data(w*h);
    Bitmap bitmap(w,h,w*4,PixelFormat32bppARGB,reinterpret_cast<BYTE*>(data.data()));
    const auto warm=[](const Color& c){
        return c.GetAlpha()>150 && c.GetR()>130 && c.GetR()>c.GetG()+24 && c.GetG()>c.GetB()+20;
    };
    int offset=0;
    const auto lit=[&](int x,int dy){
        x+=offset;
        int count=0;
        for(int y=cy+dy-4;y<=cy+dy+4;y++)
            for(int i=x-4;i<=x+4;i++)count+=warm(Color(data[y*w+i]));
        return count>=6;
    };
    const auto& atlas=lesson_art::sheet().pixels;
    // The full opaque tile (including the highlighted controls) must survive
    // both the pin illustration and the arrows around a curved window.
    const auto tile=[&](unsigned profile,int center,int band,bool mirror=false){
        const int col=band==5?0:band==6?1:int(profile);
        if(band==6)band=5;
        for(int y=0;y<lesson_art::tile_h;++y)for(int x=0;x<lesson_art::tile_w;++x){
            const auto v=atlas[(band*lesson_art::tile_h+y)*lesson_art::atlas_w+col*lesson_art::tile_w+x];
            const int dx=mirror?lesson_art::tile_w-1-x:x;
            if(Color(v).GetAlpha()==255)
                CHECK(data[(cy-lesson_art::tile_h/2+y)*w+offset+center-lesson_art::tile_w/2+dx]==v);
        }
    };
    const auto ray=[&](unsigned profile,int center){
        constexpr int stop[]={132,131,138,142};
        unsigned runs=0;bool previous=false;
        for(int x=center==99||center==270?94:92;x<stop[profile];++x){
            int pixels=0;
            const int line=cy-(156-x)/3;
            for(int y=line-3;y<=line+3;++y)pixels+=Color(data[y*w+offset+x+center-156]).GetAlpha()>128;
            if(pixels&&!previous)++runs;
            previous=pixels!=0;
        }
        CHECK(runs==4 && !previous);
    };
    using C=LessonCue;
    for(bool next:{false,true})
    for(unsigned profile=0;profile<=4;profile++)for(unsigned step=0;step<=18;step++){
        IntroCard card{};
        card.profile=profile;card.left_profile=profile;card.gesture=step;
        card.next=next;
        card.body=step==17?L"Buy~Size~Curve":step==7||step==15||step==16?L"First~Second":L"Action";
        auto layout=layout_lesson(card,50,768,[](const std::wstring&,float){return 34.f;});
        const bool shown=profile<4 && step>=1 && step<=17;
        CHECK(layout.diagram==shown);
        CHECK(layout.count==(!shown?1u:step==17?3u:step==7||step==15||step==16?2u:1u));
        if(shown&&step==17){
            CHECK(layout.rows[0].cue==C::action && layout.rows[0].text==L"Buy");
            CHECK(layout.rows[1].cue==C::stretch && layout.rows[1].text==L"Size");
            CHECK(layout.rows[2].cue==C::bend && layout.rows[2].text==L"Curve");
        }
        if(shown&&step==7)CHECK(layout.rows[0].cue==C::action && layout.rows[1].cue==C::pin);
        if(shown&&step==15)CHECK(layout.rows[0].cue==C::pages && layout.rows[1].cue==C::action);
        if(shown&&step==16)CHECK(layout.rows[0].cue==C::action && layout.rows[1].cue==C::detach);
        for(unsigned part=0;part<layout.count;part++){
            const auto cue=layout.rows[part].cue;
            CHECK(layout.rows[part].text.find(L'~')==std::wstring::npos);
            offset=lesson_diagram_offset(card,cue);
            {
                Graphics g(&bitmap);
                g.Clear(Color(0,0,0,0));
                g.SetSmoothingMode(SmoothingModeAntiAlias);
                draw_lesson_diagram(g,card,float(cy),cue);
            }
            int ink=0,orange=0,first=w,last=0;
            for(int y=0;y<h;y++)for(int x=0;x<w;x++){
                const Color p(data[y*w+x]);
                if(!p.GetAlpha())continue;
                CHECK(x>=40 && x<472);
                if(!lesson_wide_diagram(step))CHECK(x<ts3vr::lesson_next_x-ts3vr::lesson_next_size/2-8);
                CHECK(y>=8 && y<h-30);
                first=std::min(first,x);last=std::max(last,x);
                ++ink;
                orange+=warm(p);
            }
            if(!shown){CHECK(!ink);continue;}
            CHECK(ink>1400);
            const bool wide=step==2||step==4||step==5||step==8||step==11||cue!=C::action;
            const bool direction=cue==C::pages||step==13;
            const int expected=251;
            if(direction){
                // Center the stick itself. The small arrow is on its right.
                CHECK(offset+154==251);
                CHECK(last<expected+52 && first>expected-33);
            }else CHECK(std::abs(first+last+1-2*expected)<=16);
            if(cue==C::pin){
                tile(profile,154,3);
                // Gold and the green release pulse on all four sides.
                for(auto delta:std::array<POINT,4>{{{0,-25},{0,25},{-38,0},{38,0}}}){
                    const auto at=(cy+delta.y)*w+offset+delta.x;
                    CHECK(data[at+58]==0xffffd05au);
                    CHECK(data[at+250]==0xff39f876u);
                    const int stride=delta.x?1:w;
                    for(const auto x:{58,250})for(int sign:{-1,1})
                        CHECK(data[at+x+2*stride*sign]!=data[at+x]);
                }
                continue;
            }
            if(cue==C::detach){tile(profile,254,1);continue;}
            if(cue==C::pages){tile(profile,154,profile==3?6:4);CHECK(orange>=6);continue;}
            if(cue==C::stretch || cue==C::bend){
                tile(profile,72,1,true);
                tile(profile,236,cue==C::stretch?1:3);
                CHECK(orange>=12);
                if(cue==C::bend){
                    // The middle arches up. No repeated light band at the bottom.
                    const auto mid=cy*w+offset+154;
                    CHECK(Color(data[mid-26*w]).GetAlpha()==255);
                    CHECK(Color(data[mid+22*w]).GetAlpha()==0);
                    CHECK(Color(data[mid+19*w+35]).GetAlpha()>0);
                    CHECK(Color(data[mid+7*w]).GetR()<Color(data[mid-18*w]).GetR());
                }
                if(cue==C::stretch){
                    for(int y=cy-39;y<cy+39;++y)for(int i=-30;i<30;++i)
                        CHECK(data[y*w+offset+72+i]==data[y*w+offset+236-1-i]);
                }
                continue;
            }
            if(step==7||step==12){
                tile(profile,156,0);ray(profile,156);CHECK(!orange);continue;
            }
            CHECK(orange>=6);
            constexpr int gripX[]={0,-4,1,3},gripY[]={3,5,6,9};
            constexpr int triggerX[]={-18,-20,-10,-3},triggerY[]={-12,-15,-2,-4};
            const auto squeezed=[&](int x){return lit(x+gripX[profile],gripY[profile]);};
            const auto pressed=[&](int x){return lit(x+triggerX[profile],triggerY[profile]);};
            if(step==1){
                tile(profile,154,1);
                CHECK(squeezed(154)&&!pressed(154));
                if(profile==1)CHECK(!lit(169,9));
            }else if(step==2||step==4||step==5){
                const int l=step==5?92:126, r=step==5?216:192;
                tile(profile,r,1);tile(profile,l,1,true);
                CHECK(squeezed(r)&&!pressed(r));
                for(int y=cy-39;y<cy+39;++y)for(int i=-30;i<30;++i)
                    CHECK(data[y*w+offset+l+i]==data[y*w+offset+r-1-i]);
            }else if(step==8){
                tile(profile,248,2);ray(profile,248);
                CHECK(pressed(248)&&!squeezed(248));
                CHECK(Color(data[cy*w+offset+61]).GetAlpha()==255);
            }else if(step==11){
                tile(profile,99,2);tile(profile,270,0);
                ray(profile,99);ray(profile,270);
                CHECK(pressed(99)&&!pressed(270)&&!squeezed(99)&&!squeezed(270));
                const auto mood=Color(data[(cy-24)*w+offset+192]);
                CHECK(mood.GetG()>mood.GetB()&&mood.GetG()>mood.GetR());
            }else if(step==13){
                tile(profile,154,profile==3?5:4);
                constexpr int dx[]={0,-3,-3,8},dy[]={-27,-28,-13,-5};
                CHECK(lit(154+dx[profile],dy[profile]));
            }else{
                int x=step==9?154:156;
                if(step!=9)ray(profile,x);
                tile(profile,x,2);CHECK(pressed(x)&&!squeezed(x));
            }
        }
    }
    const auto& pixels=lesson_art::sheet().pixels;
    constexpr int stride=lesson_art::atlas_w*lesson_art::tile_h;
    for(int i=0;i<stride;++i){
        const auto neutral=pixels[i],grip=pixels[i+stride],trigger=pixels[i+2*stride];
        CHECK(grip==neutral || trigger==neutral);
        CHECK(pixels[i+3*stride]==(grip==neutral?trigger:grip));
    }
    IntroCard mixed{};mixed.profile=0;mixed.gesture=5;
    CHECK(!has_lesson_diagram(mixed));
    mixed.gesture=4;
    CHECK(!has_lesson_diagram(mixed));
    mixed.gesture=5;
    mixed.left_profile=1;
    CHECK(has_lesson_diagram(mixed));
    {
        Graphics g(&bitmap);g.Clear(Color(0,0,0,0));
        draw_lesson_diagram(g,mixed,float(cy));
    }
    offset=lesson_diagram_offset(mixed);
    CHECK(lit(96,13)&&!lit(212,13)); // Index left, Touch right
    mixed.gesture=17;mixed.body=L"A~B~C";
    offset=lesson_diagram_offset(mixed,C::bend);
    {
        Graphics g(&bitmap);g.Clear(Color(0,0,0,0));
        draw_lesson_diagram(g,mixed,float(cy),C::bend);
    }
    tile(1,72,1,true);tile(0,236,3);
    mixed.left_profile=4;
    auto single=layout_lesson(mixed,50,768,[](const std::wstring&,float){return 34.f;});
    CHECK(single.count==1 && single.diagram && single.rows[0].text==L"A\n\nB\n\nC");
}
} // namespace lesson_diagram_tests


void test_owned_vtable_reset_recovery() {
    using namespace ts3vr;
    int first=0, second=0, foreign=0;
    auto** table=static_cast<void**>(VirtualAlloc(nullptr,4096,MEM_COMMIT|MEM_RESERVE,PAGE_READWRITE));
    CHECK(table);
    table[92]=&first;table[94]=&foreign;
    DWORD before=0;CHECK(VirtualProtect(table,4096,PAGE_READONLY,&before));
    CHECK(restore_owned_vtable_entry(&table[92],&first,&second)==OwnedHookRestore::Restored);
    CHECK(table[92]==&second);
    CHECK(restore_owned_vtable_entry(&table[92],&first,&second)==OwnedHookRestore::Unchanged);
    CHECK(restore_owned_vtable_entry(&table[94],&first,&second)==OwnedHookRestore::Unowned);
    CHECK(table[94]==&foreign);
    CHECK(restore_owned_vtable_entry(&table[92],nullptr,&second)==OwnedHookRestore::Failed);
    CHECK(restore_owned_vtable_entry(&table[92],&second,&second)==OwnedHookRestore::Failed);
    MEMORY_BASIC_INFORMATION region{};CHECK(VirtualQuery(table,&region,sizeof(region))==sizeof(region));
    CHECK(region.Protect==PAGE_READONLY);
    CHECK(VirtualFree(table,0,MEM_RELEASE));
}

struct CopyTestShader {int references=1;void AddRef(){++references;}void Release(){--references;}};
struct CopyTestDevice {
    CopyTestShader* shader;std::array<float,64> constants{};D3DVIEWPORT9 viewport{};
    std::array<unsigned,64> unrelated{};unsigned fail=0;
    explicit CopyTestDevice(CopyTestShader* s):shader(s){if(shader)shader->AddRef();}
    ~CopyTestDevice(){if(shader)shader->Release();}
    HRESULT GetPixelShader(CopyTestShader** s){if(fail==1)return E_FAIL;*s=shader;if(shader)shader->AddRef();return S_OK;}
    HRESULT GetPixelShaderConstantF(UINT at,float* data,UINT count){if(fail==2)return E_FAIL;std::copy_n(constants.data()+at*4,count*4,data);return S_OK;}
    HRESULT GetViewport(D3DVIEWPORT9* v){if(fail==3)return E_FAIL;*v=viewport;return S_OK;}
    HRESULT SetPixelShader(CopyTestShader* s){if(s)s->AddRef();if(shader)shader->Release();shader=s;return S_OK;}
    HRESULT SetPixelShaderConstantF(UINT at,const float* data,UINT count){std::copy_n(data,count*4,constants.data()+at*4);return S_OK;}
    HRESULT SetViewport(const D3DVIEWPORT9* v){viewport=*v;return S_OK;}
};

void test_personal_copy_state(){
    CopyTestShader original,temporary;CopyTestDevice device(&original);
    for(unsigned iteration=0;iteration<1024;++iteration){
        for(unsigned i=0;i<device.constants.size();++i)device.constants[i]=float(iteration*71+i)*.125f;
        for(unsigned i=0;i<device.unrelated.size();++i)device.unrelated[i]=iteration*31+i;
        device.viewport={iteration%9,iteration%13,1024,768,0,1};
        const auto constants=device.constants;const auto unrelated=device.unrelated;const auto viewport=device.viewport;
        {ts3vr::PersonalCopyState<CopyTestDevice,CopyTestShader> state(&device);CHECK(state.valid());CHECK(original.references==3);
            device.SetPixelShader(&temporary);std::array<float,32> changed{};device.SetPixelShaderConstantF(3,changed.data(),8);
            device.viewport={0,0,2048,2048,0,1};CHECK(state.restore());
            CHECK(device.shader==&original);CHECK(device.constants==constants);CHECK(device.unrelated==unrelated);CHECK(!memcmp(&device.viewport,&viewport,sizeof(viewport)));}
        CHECK(original.references==2&&temporary.references==1);
    }
    for(unsigned failure=1;failure<=3;++failure){device.fail=failure;{ts3vr::PersonalCopyState<CopyTestDevice,CopyTestShader> state(&device);CHECK(!state.valid());CHECK(!state.restore());}CHECK(original.references==2);}
    {CopyTestDevice fixed_function(nullptr);ts3vr::PersonalCopyState<CopyTestDevice,CopyTestShader> state(&fixed_function);CHECK(state.valid());CHECK(state.restore());}
}

static void test_panel_contours(){
    using namespace ts3vr;
    NotificationInk folded{};
    folded.include({2018.5f,26.5f,2369.5f,222.5f},1920,1080);
    CHECK(!folded.visible);
    folded.include({1900.5f,44.5f,1919.5f,67.5f},1920,1080);
    folded.include({1900.5f,67.5f,1919.5f,113.5f},1920,1080);
    CHECK(folded.visible && folded.area.left==1900.5f && folded.area.right==1919.5f &&
           folded.area.top==44.5f && folded.area.bottom==113.5f);
    folded.include({1568.5f,26.5f,1919.5f,222.5f},1920,1080);
    CHECK(folded.area.left==1568.5f && folded.area.bottom==222.5f);
    static_assert(!cas_photo_layout(false,1543,912));
    static_assert(!cas_photo_layout(true,402,642));
    static_assert(cas_photo_layout(true,1543,912));
    static_assert(cas_photo_layout(true,1280,720));
    static_assert(cas_photo_width*48/1543 > .024f);
    PanelContourCache cache;
    StockDrawBands page;
    const StockUiPiece source{91,12,493,654};
    page.include(6,123,900,{91,12,493,415});
    page.include(6,123,900,{128,415,493,581});
    const auto include=[&](StockUiPiece r){cache.include(r.left,-r.bottom,r.right,-r.top,0);};
    cache.begin();
    CHECK(!page.visit(5,123,source,include) && !page.visit(6,234,source,include));
    CHECK(page.visit(6,123,source,include));
    const auto clipped=cache.finish(0);
    CHECK(clipped && clipped->sample(100,-70).inside && clipped->sample(434,-580).inside);
    CHECK(!clipped->sample(105,-480).inside && !clipped->sample(434,-606).inside);
    page.include(7,123,900,{105,32,115,46});
    CHECK(!page.visit(7,123,source,include));
    // A native popup, its parent and a contained label use one pixel map.
    std::array<StockUiPiece,2> parts{};unsigned count=0;
    stock_ui_collect_part(parts,count,{35,120,59,159});
    stock_ui_collect_part(parts,count,{10,100,210,220});
    stock_ui_collect_part(parts,count,{155,25,210,120});
    CHECK(count==2);
    cache.begin();
    for(auto r:parts)cache.include(.001f*r.left,-.001f*r.bottom,.001f*r.right,-.001f*r.top,.012f);
    ControllerSpatialUiSurface sheet;
    sheet.content_mask=cache.finish(.012f);sheet.stock_pitch=.001f;
    CHECK(sheet.on_content(37,130) && sheet.on_content(180,45) && !sheet.on_content(90,50));
    stock_ui_collect_part(parts,count,{300,20,400,40});
    CHECK(count>parts.size()); // fallback keeps the complete original input
    cache.begin();
    cache.include(0,0,.1f,.1f,0);cache.include(.100001f,0,.2f,.1f,0);
    const auto joined=cache.finish(0);
    CHECK(joined && joined->loops.size()==1 && joined->loops.front().size()==4);
    CHECK(sheet.on_content(180,45) && !sheet.on_content(90,50)); // immutable across the cache update
    cache.begin();
    cache.include(0,0,.1f,.1f,0);cache.include(.1f,.1f,.2f,.2f,0);
    const auto touching=cache.finish(0);
    CHECK(touching && touching->loops.size()==2);
    CHECK(touching->sample(.12f,.13f).inside && !touching->sample(.17f,.08f).inside);
    for(const float height:{187.f,155.f}){
        const auto catalog=stock_ui_pack_pieces({{182,900-height,912,900},{15,20,233,120}});
        cache.begin();
        for(const auto& part:catalog.pieces) {
            CHECK(std::abs(part.width/(part.source.right-part.source.left)
                          -part.height/(part.source.bottom-part.source.top))<1.e-7f);
            cache.box(part.x,part.y,part.width,part.height,.012f);
        }
        auto contour=cache.finish(.012f);
        CHECK(contour && contour->loops.size()==1 && contour->loops.front().size()==6);
        CHECK(cache.finish(.012f)==contour);
        const auto& base=catalog.pieces[0];
        const auto& cap=catalog.pieces[1];
        const float ledge=base.y+base.height*.5f+.012f;
        const float wall=cap.x+cap.width*.5f+.012f;
        CHECK(contour->sample(cap.x,cap.y).inside && contour->sample(base.x,base.y).inside);
        CHECK(!contour->sample(base.x,cap.y).inside);
        CHECK(contour->sample(cap.x,ledge).squared>.001f); // no internal line
        CHECK(contour->sample(wall,cap.y).squared<1.e-12f);
        CHECK(contour->sample(base.x,ledge).squared<1.e-12f);
        for(float scale:{.35f,.496302f,1.f,1.9f})for(float curve:{0.f,.44f,1.22f}){
            UiPanel p;p.scale=scale;p.curvature=curve;p.contour=contour;
            p.left=-catalog.width*.5f;p.right=-p.left;p.bottom=-catalog.height*.5f;p.top=-p.bottom;
            const auto ray=[&](float x,float y){
                const auto point=hand_panel_bend(p,{x*scale,y*scale,0});
                float u=0,v=0,t=0;
                return hand_panel_ray(p,{point+UiVec{0,0,.24f},{}},u,v,t,.008f);
            };
            CHECK(!ray(.15f,cap.y));
            CHECK(ray(.15f,ledge-.002f));
            CHECK(ray(wall-.002f,cap.y));
            CHECK(ray(cap.x,cap.y));
            CHECK(ray(base.x,base.y));
        }
    }
    cache.begin();
    {
        const auto us=keyboard_layout(nullptr,0x0409);
        const auto de=keyboard_layout(nullptr,0x0407);
        const auto fr=keyboard_layout(nullptr,0x040c);
        const auto ru=keyboard_layout(nullptr,0x0419);
        CHECK(us[16].normal==L'y' && de[16].normal==L'z');
        CHECK(us[36].upper==L'Z' && de[36].upper==L'Y');
        CHECK(de[21].upper==L'Ü' && de[47].normal==L'ß');
        CHECK(fr[11].normal==L'a' && fr[23].normal==L'q' && fr[1].upper==L'2');
        CHECK(ru[11].normal==L'й' && ru[49].upper==L'Ё');
        const auto actual=keyboard_layout(GetKeyboardLayout(0),0x0409);
        bool seen[128]{};
        for(const auto& k:actual){
            const auto code=keyboard_scan(k);
            if(!code){CHECK(k.label);continue;}
            CHECK(code<128 && !seen[code] && k.normal && k.upper);
            seen[code]=true;
        }
    }
    for(const auto& k:kTextKeyboardKeys)
        cache.include(.045f*k.column,-.045f*(k.row+1),.045f*(k.column+k.columns),-.045f*k.row,.012f);
    const auto keys=cache.finish(.012f);
    CHECK(keys && keys->loops.size()==1 && keys->loops[0].size()==8);
    CHECK(!keys->sample(.02f,-.21f).inside && !keys->sample(.52f,-.21f).inside);
    CHECK(keys->sample(.27f,-.21f).inside);
    cache.begin();cache.box(0,0,.04f,.04f,.004f);cache.box(.14f,0,.04f,.04f,.004f);
    const auto separate=cache.finish(.004f);
    CHECK(separate && separate->loops.size()==2 && !separate->sample(.07f,0).inside);
    CHECK(separate->sample(0,0).loop!=separate->sample(.14f,0).loop);
    cache.begin();CHECK(!cache.finish(.004f));
    for(unsigned n=1;n<=12;++n){
        cache.begin();
        cache.box(0,0,.05f,.159f,.004f);
        for(unsigned j=0;j<n;++j)cache.box(-.043f,-.063f+.033f*j,.03f,.03f,.004f);
        const auto household=cache.finish(.004f);
        CHECK(household && household->loops.size()==1);
        CHECK(household->sample(-.043f,-.063f+.033f*(n-1)).inside);
        CHECK(!household->sample(-.043f,-.063f+.033f*n).inside);
    }
}

int main(int argc,char** argv) {
    try {
        {
            using namespace ts3vr;
            CHECK(valid_wrist_angle(-20) && valid_wrist_angle(20));
            CHECK(!valid_wrist_angle(-25) && !valid_wrist_angle(4));
            for(unsigned hand:{0u,1u})for(bool palm:{false,true}){
                UiPose face{{.11f,-.2f,.09f},ui_euler(17,-19,32)};
                if(palm)face=hand_panel_inside(face);
                for(int deg:{-20,0,20}){
                    const auto changed=wrist_panel_angle(face,hand,deg);
                    CHECK(ui_length(changed.p-face.p)<.00001f);
                    const auto axis=ui_rotate(ui_inverse(face.q),ui_rotate(changed.q,{0,0,1}));
                    CHECK(std::abs(axis.y)<.00001f);
                    CHECK(std::abs(axis.x-std::sin((hand?-deg:deg)*.017453293f))<.00001f);
                }
            }
            GodNavigation n;
            n.offset={7,-9,12};n.yaw=43;n.scale=60;
            n.physical_offset=god_rotate(n.yaw,{.42f,-.13f,-.26f})*n.scale;
            const auto eye=n.offset+n.physical_offset;
            n.owner=1;n.second=0;n.released={true,true};
            god_recenter_in_place(n,77);
            CHECK(ui_length(n.offset-eye)<.00001f && n.owner<0 && n.second<0);
            CHECK(n.generation==77 && n.yaw==43 && n.scale==60 && !n.released[0]);
            god_recenter_in_place(n,78);
            CHECK(ui_length(n.offset-eye)<.00001f);
            const auto correction=god_focus_adjustment({-1,0,0},{3,-7,4});
            CHECK(ui_length(correction-UiVec{-2,0,4})<.00001f);
            CHECK(ui_length(god_focus_adjustment({0,1,0},{3,-7,4}))==0);
            // A camera lookup must put the Sim in front even if the
            // headset moved after the town flythrough or the user turned.
            for(float angle:{-173.f,-90.f,0.f,31.f,138.f}){
                const auto back=god_rotate(angle,{0,0,1});
                for(float scale:{1.f,8.f,32.f,60.f}){
                    const auto physical=UiVec{.16f,-.06f,.21f}*scale;
                    const UiVec target{3,-7,4};
                    const auto focus=god_focus_placement(back*.83f+UiVec{0,.4f,0},target,physical);
                    const auto eye=focus.anchor_delta+physical;
                    CHECK(ui_length(eye+focus.target_from_eye-target)<.0001f);
                    CHECK(ui_length(focus.target_from_eye-(UiVec{0,-7,0}-back*5.f))<.0001f);
                    CHECK(std::abs(eye.y)<.0001f);
                }
            }
            bool building=false;
            CHECK(!god_return_to_live(building,true,false));
            CHECK(!god_return_to_live(building,true,true) && building);
            CHECK(!god_return_to_live(building,false,false) && building);
            CHECK(!god_return_to_live(building,true,true));
            CHECK(god_return_to_live(building,true,false) && !building);
            CHECK(!god_return_to_live(building,true,false));
            god_camera_button(0x8feffa03u,100);
            CHECK(god_mode_guard_until.load()>100 && !god_portrait_until.load());
            god_camera_button(0x54534801u,200);
            CHECK(!god_mode_guard_until.load() && god_portrait_until.load()>200);
            god_portrait_until=0;
        }
        if(argc==2 && std::string(argv[1])=="--entry-layout"){
            using namespace ts3vr;
            const auto directory=std::filesystem::temp_directory_path()/
                ("ts3vr-entry-layout-"+std::to_string(GetCurrentProcessId())+"-"+std::to_string(GetTickCount64()));
            CHECK(std::filesystem::create_directory(directory));
            const auto calibration=directory/"calibration.txt";
            const auto layout=calibration.wstring()+L".panels";
            std::ofstream(layout)<<"TS3VR-PERSONAL-PANELS 1\n"
                <<"5 1 0 -.06 -.68 0 0 0 1 .406 0\n"
                <<"109 1 .08 -.15 -.66 0 0 0 1 .56 0\n"
                <<"114 1 0 -.12 -.66 0 0 0 1 .40 0\n";
            SetEnvironmentVariableW(L"TS3VR_HAND_UI_CALIBRATION_FILE",calibration.c_str());
            hand_panel_set_head({0,1.7f,0},{});
            hand_panel_reset_editor_workspace(HandPanelScope::Entry);
            UiPanel p;p.valid=true;p.scale=1;p.detached=true;
            p.pose=p.dock={{0,1.5f,-.5f},{}};
            constexpr auto page=hand_panel_editor_first+1;
            p.stock_owner=10;p.entry_choices=true;
            hand_panel_publish_personal(page,p,true);
            CHECK(std::abs(hand_panels()[page].scale-.4f)<1e-6f);
            p.stock_owner=11;p.entry_choices=false;
            hand_panel_publish_personal(page,p,true);
            CHECK(std::abs(hand_panels()[page].scale-.56f)<1e-6f);
            CHECK(std::abs(hand_panels()[page].pose.p.x-.08f)<1e-6f);
            p.stock_owner=10;p.entry_choices=true;
            hand_panel_publish_personal(page,p,true);
            CHECK(std::abs(hand_panels()[page].scale-.4f)<1e-6f);
            p.entry_choices=false;p.stock_owner=12;p.shared_modal=true;
            hand_panel_publish_personal(hand_panel_editor_modal,p);
            CHECK(std::abs(hand_panels()[hand_panel_editor_modal].scale-.406f)<1e-6f);
            p.stock_owner=13;p.shared_modal=false;
            hand_panel_publish_personal(hand_panel_editor_modal,p);
            CHECK(hand_panels()[hand_panel_editor_modal].scale==1.f);
            hand_panel_reset_editor_workspace(HandPanelScope::Gameplay);
            p.shared_modal=true;p.stock_owner=14;
            hand_panel_publish_personal(5,p);
            CHECK(std::abs(hand_panels()[5].scale-.406f)<1e-6f);
            // The real options menu temporarily replaces the live dialog
            // pose and scale. The next native confirmation may arrive
            // without an invalid/empty frame between the owners.
            p.shared_modal=false;p.stock_owner=15;
            hand_panel_publish_personal(5,p);
            auto& menu=const_cast<UiPanel&>(hand_panels()[5]);
            menu.scale=.88f;menu.pose.p={0,1.68f,-.7f};
            p.shared_modal=true;p.stock_owner=16;
            hand_panel_publish_personal(5,p);
            CHECK(std::abs(hand_panels()[5].scale-.406f)<1e-6f);
            CHECK(std::abs(hand_panels()[5].pose.p.y-1.64f)<1e-6f);
            CHECK(std::abs(hand_panels()[5].pose.p.z+.68f)<1e-6f);
            std::filesystem::remove(layout);
            std::filesystem::remove(directory);
            std::cout<<"entry choice, library and shared standard dialog placement passed\n";
            return 0;
        }
        if(argc==3 && std::string(argv[1])=="--sim-hud-art"){
            using namespace ts3vr;
            // Direct output of the exact CPU presentation painter for visual
            // review. No Stock state is synthesized or game code executed.
            const std::filesystem::path destination(argv[2]);
            HandUiPresentationItem item;item.id=0x54535047u;item.enabled=true;
            item.browser_sim_hud=true;item.aspect=sim_hand_hud_atlas_width/sim_hand_hud_atlas_height;
            item.wish_offer_separated=hand_ui_wish_offer_art_ready();
            item.fill_color=0xff12cb48;item.mood_marker=.377f;
            for(unsigned n=0;n<3;++n){
                item.fill=n==0?.2f:n==1?.55f:1.f;item.wish_offer_gold=n==2;
                std::vector<uint32_t> pixels;uint32_t width=0,height=0;
                CHECK(hand_ui_presentation_pixels({item},pixels,width,height));
                CHECK(width>=832&&height>=3840);
                std::ofstream raw(destination/("mood-"+std::to_string(n)+".bgra"),std::ios::binary);
                for(unsigned row=3072;row<3840;++row)
                    raw.write(reinterpret_cast<const char*>(pixels.data()+row*width),832*4);
                CHECK(bool(raw));
            }
            std::cout<<"HUD painter snapshots generated; local wish art="<<item.wish_offer_separated<<"\n";
            return 0;
        }
        {
            ts3vr::SubmittedFrontendRoom room{};
            ts3vr::OpenXRControllerSnapshot pose{};
            pose.session_focused=pose.sync_succeeded=pose.sample_complete=true;
            pose.predicted_display_time=1000000000;
            CHECK(!room.fresh(pose,250));
            room={pose.predicted_display_time,250};
            CHECK(room.fresh(pose,250));
            pose.predicted_display_time+=13888889;
            CHECK(room.fresh(pose,265));
            CHECK(!room.fresh(pose,249));
            CHECK(!room.fresh(pose,301));
            pose.session_focused=false;CHECK(!room.fresh(pose,266));
            pose.session_focused=true;pose.sync_succeeded=false;CHECK(!room.fresh(pose,266));
            pose.sync_succeeded=true;pose.sample_complete=false;CHECK(!room.fresh(pose,266));
            pose.sample_complete=true;
            pose.predicted_display_time=room.display_time-1;CHECK(!room.fresh(pose,266));
            pose.predicted_display_time=room.display_time+50000001;CHECK(!room.fresh(pose,266));
        }
        test_sim_trigger_ownership();
        test_panel_contours();
        {
            {
                constexpr auto& boxes=ts3vr::sim_hand_hud_boxes;
                for(int n=0;n<=100;++n){
                    const float edge=ts3vr::live_hand_wishes.right();
                    const float end=ts3vr::live_hand_moodlets.right();
                    CHECK(std::abs(end-ts3vr::sim_hand_drawer_travel(.01f*n)-edge-(end-edge)*.01f*n)<.00001f);
                }
                for(unsigned i=1;i<=4;++i) {
                    CHECK(boxes[i].width==boxes[i].height);
                    CHECK(boxes[i].width==boxes[1].width);
                    CHECK(boxes[i].bottom()>ts3vr::live_hand_floor_up.top());
                }
                CHECK(boxes[1].right()<boxes[2].left());
                CHECK(boxes[1].bottom()>boxes[3].top());
                CHECK(boxes[0].bottom()>boxes[1].top());
                CHECK(boxes[ts3vr::sim_hand_wish_previous].right()<boxes[0].left());
                CHECK(boxes[ts3vr::sim_hand_wish_next].left()>boxes[0].right());
                for(unsigned i:{ts3vr::sim_hand_wish_previous,ts3vr::sim_hand_wish_next}) {
                    CHECK(boxes[i].top()==boxes[0].top());
                    CHECK(boxes[i].bottom()==boxes[0].bottom());
                    const bool next=i==ts3vr::sim_hand_wish_next;
                    const auto grey=ts3vr::sim_hand_arrow_image(next,false,false);
                    CHECK(grey.bottom()>ts3vr::sim_hand_arrow_image(next,true).top());
                    CHECK(grey.y==ts3vr::sim_hand_arrow_image(next,true,false).y);
                }
                const auto& meter=boxes[ts3vr::sim_hand_meter_slot];
                const auto& effects=boxes[ts3vr::sim_hand_moodlets_slot];
                CHECK(meter.width>0 && meter.height>meter.width);
                CHECK(meter.left()>ts3vr::live_hand_moodlets.left());
                CHECK(meter.right()<effects.left());
                CHECK(meter.top()<ts3vr::live_hand_moodlets.top());
                CHECK(meter.bottom()>ts3vr::live_hand_moodlets.bottom());
                CHECK(effects.right()<ts3vr::live_hand_moodlets.right());
                CHECK(boxes[5].bottom()>boxes[0].top());
                const auto& task=boxes[ts3vr::sim_hand_task_body];
                const auto& toggle=boxes[ts3vr::sim_hand_task_toggle];
                CHECK(task.bottom()<ts3vr::live_hand_moodlets.top());
                CHECK(toggle.bottom()<ts3vr::sim_hand_task_seam);
                CHECK(toggle.top()>ts3vr::sim_hand_task_seam);
                CHECK(task.bottom()<ts3vr::sim_hand_task_seam);
                CHECK(task.bottom()>boxes[ts3vr::sim_hand_moodlets_slot].top());
                CHECK(std::fabs((toggle.x-task.left())/task.width-173.f/191.f)<1e-5f);
                CHECK(std::fabs((task.top()-toggle.y)/task.height-68.f/80.f)<1e-5f);
                for(unsigned i=0;i<boxes.size();++i)
                    CHECK(ts3vr::sim_hand_drawer(i)==(i==6 || i==7 || i==8 || i==9));
            }
            ts3vr::SimHandHudGlide glide;
            CHECK(glide.advance(1000,1000,true)==0.f);
            CHECK(std::fabs(glide.fraction(1150)-.5f)<1e-6f);
            CHECK(glide.fraction(1300)==1.f);
            const float before=glide.fraction(1149);
            const float at=glide.fraction(1150);
            CHECK(glide.advance(1150,1150,false)==at);
            CHECK(std::fabs((glide.fraction(1151)-at)-(at-before))<.00015f);
            CHECK(glide.fraction(1200)>at);
            CHECK(glide.fraction(1375)<at);
            CHECK(glide.fraction(1450)==0.f);
            for(unsigned elapsed=1;elapsed<300;++elapsed) {
                ts3vr::SimHandHudGlide interrupted;
                interrupted.advance(1000,1000,true);
                interrupted.advance(1000+elapsed,1000+elapsed,false);
                for(unsigned later=0;later<=300;++later) {
                    const float value=interrupted.fraction(1000+elapsed+later);
                    CHECK(value>=0.f && value<=1.f);
                }
            }
        }
        {
            using ts3vr::vr_eye_near_clip;
            CHECK(std::fabs(vr_eye_near_clip(.25f,3000.f,1.f,1.f)-.05f)<1e-7f);
            CHECK(std::fabs(vr_eye_near_clip(.25f,3000.f,1.f,4.f)-.20f)<1e-7f);
            CHECK(vr_eye_near_clip(.25f,3000.f,1.f,5.f)==.25f);
            CHECK(vr_eye_near_clip(.25f,3000.f,1.f,60.f)==.25f);
            CHECK(vr_eye_near_clip(.02f,3000.f,1.f,1.f)==.02f);
            CHECK(vr_eye_near_clip(.25f,3000.f,.001f,1.f)==.002f);
            CHECK(vr_eye_near_clip(.0015f,3000.f,.001f,1.f)==.0015f);
            const float nan=std::numeric_limits<float>::quiet_NaN();
            for(float invalid:{0.f,-1.f,nan,std::numeric_limits<float>::infinity()}) {
                CHECK(vr_eye_near_clip(.25f,3000.f,invalid,1.f)==.25f);
                CHECK(vr_eye_near_clip(.25f,3000.f,1.f,invalid)==.25f);
            }
            CHECK(vr_eye_near_clip(.25f,.25f,1.f,1.f)==.25f);
            CHECK(vr_eye_near_clip(.25f,nan,1.f,1.f)==.25f);
            CHECK(vr_eye_near_clip(.25f,3000.f,std::numeric_limits<float>::max(),60.f)==.25f);
            CHECK(std::isnan(vr_eye_near_clip(nan,3000.f,1.f,1.f)));
        }
        test_owned_vtable_reset_recovery();
        test_stock_dxt_joined_rows();
        test_stock_dxt_floating_status();
        test_personal_copy_state();
        {
            // Identical world rays do not imply identical physical Aim poses
            // when the same hand also moved the God anchor.
            struct Pick {int camera=7;float aim=.12f;};
            ts3vr::PickSubmissionReceipts<Pick,2> queries;
            const auto first=queries.begin(1,Pick{});
            CHECK(first&&queries.peek(1).payload.aim==.12f);
            const auto completed=queries.take(1,first);
            CHECK(completed.serial==first&&!queries.take(1,first).serial);
            const auto next=queries.begin(1,Pick{7,.16f});
            CHECK(next!=first&&queries.peek(1).payload.aim==.16f);
            CHECK(!queries.take(1,first).serial); // Old completion cannot consume replacement.
            CHECK(queries.peek(1).serial==next);
            CHECK(queries.begin(2,Pick{}));
            CHECK(!queries.begin(3,Pick{})); // Capacity fails closed.
            CHECK(queries.peek(1).serial==next);
            queries.invalidate(1);CHECK(!queries.peek(1).serial);
            const auto reused=queries.begin(1,Pick{7,.20f});
            CHECK(reused!=next&&!queries.take(1,next).serial);
            CHECK(queries.take(1,reused).payload.aim==.20f);
            CHECK(!queries.begin(0,Pick{}));
        }
        CHECK(ts3vr::stock_original_declined_world(0,0,0));
        // Never hide an unexplained or partly completed World traversal.
        CHECK(!ts3vr::stock_original_declined_world(1,1,0));
        CHECK(!ts3vr::stock_original_declined_world(0,1,0));
        CHECK(!ts3vr::stock_original_declined_world(1,0,0));
        CHECK(!ts3vr::stock_original_declined_world(0,0,1));
        CHECK(!ts3vr::stock_original_declined_world(255,255,0));
        // Tests must never derive persistence from a production log path or cwd.
        // All in-process panel writes belong to this disposable temp fixture.
        wchar_t app_data[32768]{};const auto app_length=GetEnvironmentVariableW(L"LOCALAPPDATA",app_data,32768);
        const auto test_temp=app_length&&app_length<32768?std::filesystem::path(app_data)/L"Temp":std::filesystem::temp_directory_path();
        const auto test_root=test_temp/
            (L"ts3vr-hand-unit-"+std::to_wstring(GetCurrentProcessId())+L"-"+std::to_wstring(GetTickCount64()));
        std::filesystem::create_directories(test_root);
        const auto test_calibration=test_root/L"calibration.txt";
        SetEnvironmentVariableW(L"TS3VR_HAND_UI_CALIBRATION_FILE",test_calibration.c_str());
        {
            SetEnvironmentVariableW(L"TS3VR_DIAG_FRAME_SAMPLES",L"1");
            SetEnvironmentVariableW(L"TS3VR_RUN_DIR",test_root.c_str());
            ts3vr::FrameSamples<3> samples;
            samples.cadence(40,10,0);samples.add(1,3,1,1.25);samples.add(1,4,1,.75);
            std::thread foreign([&]{samples.add(2,11.5,1,2.5);});foreign.join();
            CHECK(!std::filesystem::exists(test_root/L"frame-samples.csv"));
            samples.cadence(37,10,1);samples.add(2,100,1);
#if defined(TS3VR_PLAYER_BUILD)
            CHECK(!samples.seal());
            CHECK(!std::filesystem::exists(test_root/L"frame-samples.csv"));
#else
            CHECK(samples.seal());CHECK(!samples.seal());
            std::ifstream trace(test_root/L"frame-samples.csv");std::string all((std::istreambuf_iterator<char>(trace)),{});
            CHECK(all.find("bounded_completed_intervals=1,overflow=0,allocation_failed=0,last_partial_interval_discarded=1")!=std::string::npos);
            CHECK(all.find("37.000000,10.000000,3.000000,4.000000,1,0,1")!=std::string::npos);
            CHECK(all.find(",7.000000,2,")!=std::string::npos);
            CHECK(all.find(",7.000000,2,2.000000,0.000000,0.000000")!=std::string::npos);
            CHECK(all.find(",11.500000,1,2.500000,11.500000,2.500000")!=std::string::npos);
            // Match a duration column, never digits inside the real UTC time.
            CHECK(all.find(",100.000000,")==std::string::npos);
#endif
            SetEnvironmentVariableW(L"TS3VR_RUN_DIR",nullptr);SetEnvironmentVariableW(L"TS3VR_DIAG_FRAME_SAMPLES",nullptr);
        }
        {
            // Exact full-raster parity across value edits, layout changes,
            // immutable images, discarded states and explicit release. This
            // exercises the production incremental painter, not a replica.
            using namespace ts3vr;
            std::vector<HandUiPresentationItem> items(12);
            for(size_t i=0;i<items.size();++i){items[i].id=0x10000+uint32_t(i);items[i].enabled=true;items[i].caption=L"Stock copied text";items[i].label=L"Localized \u00e4\u00f6\u00fc";items[i].aspect=1.2f+float(i%3)*.15f;}
            HandUiPresentationItem page;page.id=0x54535047;page.aspect=1.5f;page.enabled=true;
            page.page_row_count=3;page.page_rows[0]=L"First row";page.page_rows[1]=L"Second row";page.page_rows[2]=L"Third row";
            page.page_row_fills[0]=.25f;page.page_row_fills[1]=.75f;page.page_images.resize(3);
            items.push_back(page);
            auto parity=[&]{std::vector<uint32_t> original,incremental;uint32_t w=0,h=0,W=0,H=0;
                CHECK(hand_ui_presentation_pixels(items,original,w,h));
                CHECK(hand_ui_presentation_incremental_pixels(items,incremental,W,H));
                CHECK(w==W&&h==H&&original==incremental);};
            parity();parity();
            // The folded drawer shares a texture with all the other controls.
            // Test the first unmeasured frame, then changing levels and tint.
            items.back().browser_sim_hud=true;
            items.back().aspect=sim_hand_hud_atlas_width/sim_hand_hud_atlas_height;
            parity();
            items.back().fill_color=0xff12cb48;
            for(float level:{.05f,.5f,.95f,1.f,0.f}){items.back().fill=level;parity();}
            items.back().fill_color=0xffb34510;items.back().fill=.5f;parity();
            items.back().mood_marker=.377f;parity();
            items.back().wish_offer_separated=true;parity();
            items.back().wish_offer_gold=true;parity();
            items.back().wish_offer_gold=false;parity();
            items.back()=page;parity();
            for(unsigned i=0;i<48;++i){auto& item=items[i%12];item.selected=!item.selected;item.enabled=i%4!=0;
                item.fill=float(i%17)/16;item.fill_color=0xff00aaff;item.caption=L"Current value "+std::to_wstring(i);
                if(i%5==0){auto image=std::make_shared<HandUiImagePixels>();image->width=image->height=4;image->argb.assign(16,0xff000000u|i*123456u);item.image=image;}
                if(i%7==0)items.back().page_rows[1]=L"Changed copied row "+std::to_wstring(i);
                parity();
            }
            items[0].id=0x8FEFFA02;parity();items[0].id=0x8FEFFA04;parity();
            items[3].aspect=.6f;parity();items[3].aspect=3.4f;parity();
            items.erase(items.begin()+2);parity();items.insert(items.begin()+1,items[3]);parity();
            items.back().view_scroll_y=25;parity();
            HandUiPresentationItem hidden;hidden.id=0x1BA48C01;hidden.enabled=true;items.insert(items.begin()+2,hidden);parity();
            items[2].caption=L"Invisible navigation value changed";parity();
            auto invalid=items;invalid[0].aspect=0;std::vector<uint32_t> pixels;uint32_t w=0,h=0;
            CHECK(!hand_ui_presentation_incremental_pixels(invalid,pixels,w,h));parity();
            hand_ui_presentation_release();parity();
            items.clear();parity();hand_ui_presentation_release();
        }
        {
            using namespace ts3vr;
            SYSTEM_INFO info{};GetSystemInfo(&info);const size_t page=info.dwPageSize;
            auto* allocation=static_cast<unsigned char*>(VirtualAlloc(nullptr,page*4,MEM_RESERVE|MEM_COMMIT,PAGE_READWRITE));CHECK(allocation);
            FreshMemoryQueryHints<4> hints;
            auto* high=allocation+page*3+16;
            const auto fresh=[](const void* p,PMEMORY_BASIC_INFORMATION m,SIZE_T z){return VirtualQuery(p,m,z);};
            const auto compare=[&](const void* p,size_t n){
                OwnedStockReadableRegions<8> original,current;
                const bool a=original.readable(p,n,fresh);
                const bool b=current.readable(p,n,[&](const void* at,PMEMORY_BASIC_INFORMATION m,SIZE_T z){return hints.query(at,m,z,fresh);});
                CHECK(a==b);return b;
            };
            CHECK(compare(high,4));CHECK(compare(allocation+16,4));CHECK(compare(high,4));CHECK(hints.accepted_probes()>0);
            DWORD previous=0;CHECK(VirtualProtect(allocation,page,PAGE_NOACCESS,&previous));
            CHECK(compare(high,4));CHECK(hints.fallback_probes()>0);CHECK(!compare(allocation+16,4));
            CHECK(VirtualProtect(allocation,page,PAGE_READWRITE,&previous));
            CHECK(VirtualProtect(allocation+page,page,PAGE_READWRITE|PAGE_GUARD,&previous));
            CHECK(!compare(allocation+page+16,4));MEMORY_BASIC_INFORMATION guarded{};CHECK(VirtualQuery(allocation+page,&guarded,sizeof(guarded)));CHECK(guarded.Protect&PAGE_GUARD);
            CHECK(VirtualProtect(allocation+page,page,PAGE_READWRITE,&previous));
            CHECK(VirtualProtect(allocation+page*2,page,PAGE_READONLY,&previous));
            CHECK(!compare(allocation+page*3-4,8));CHECK(compare(allocation+page*2+16,4));
            CHECK(VirtualFree(allocation,0,MEM_RELEASE));CHECK(!compare(high,4));
            auto* reused=static_cast<unsigned char*>(VirtualAlloc(allocation,page*4,MEM_RESERVE|MEM_COMMIT,PAGE_READONLY));
            if(reused){CHECK(compare(reused+page*3+16,4));CHECK(VirtualFree(reused,0,MEM_RELEASE));}
            CHECK(!compare(nullptr,4));CHECK(!compare(high,0));
        }
        {
            // Validate the optional one-page admission against real Win32
            // protections, including a change between consecutive callbacks.
            SYSTEM_INFO si{};GetSystemInfo(&si);const size_t page=si.dwPageSize;
            auto* p=static_cast<unsigned char*>(VirtualAlloc(nullptr,page*5,MEM_RESERVE|MEM_COMMIT,PAGE_READWRITE));
            CHECK(p);
            for(size_t i=0;i<5;++i)p[page*i]=1;
            DWORD previous{};
            CHECK(VirtualProtect(p+2*page,page,PAGE_READONLY,&previous));
            CHECK(VirtualProtect(p+3*page,page,PAGE_READWRITE|PAGE_GUARD,&previous));
            CHECK(VirtualProtect(p+4*page,page,PAGE_NOACCESS,&previous));
            unsigned calls=0;
            const auto os=[&](const void* at,PMEMORY_BASIC_INFORMATION info,SIZE_T length){
                ++calls;return VirtualQuery(at,info,length);
            };
            CHECK(!ts3vr::resident_stock_image_field(nullptr,4));
            CHECK(!ts3vr::resident_stock_image_field(p,0));
            CHECK(!ts3vr::resident_stock_image_field(p,SIZE_MAX));
            CHECK(!ts3vr::resident_stock_image_field(p+page-1,2));
            CHECK(!ts3vr::resident_stock_image_field(p+3*page,4));
            CHECK(!ts3vr::resident_stock_image_field(p+4*page,4));
            SetLastError(ERROR_INVALID_FUNCTION);
            const bool hot=ts3vr::resident_stock_image_field(p,36);
            CHECK(GetLastError()==ERROR_INVALID_FUNCTION);
            {
                ts3vr::OwnedStockReadableRegions<2> images;
                CHECK(images.readable(p,36,os,true));
                if(hot)CHECK(calls==0);
                CHECK(images.readable(p+page-4,4,os,true));
                CHECK(images.readable(p+page-2,4,os,true));
                CHECK(calls>=1);
                CHECK(!images.readable(p+2*page-2,4,os,true));
                CHECK(images.readable(p+2*page,36,os,true));
                CHECK(!images.readable(p+3*page,4,os,true));
                CHECK(!images.readable(p+4*page,4,os,true));
            }
            MEMORY_BASIC_INFORMATION guard{};
            CHECK(VirtualQuery(p+3*page,&guard,sizeof(guard)));
            CHECK((guard.Protect&PAGE_GUARD)!=0);
            CHECK(VirtualProtect(p,page,PAGE_NOACCESS,&previous));
            ts3vr::OwnedStockReadableRegions<2> next;
            CHECK(!next.readable(p,36,os,true));
            CHECK(VirtualFree(p+page,page,MEM_DECOMMIT));
            CHECK(!next.readable(p+page,36,os,true));
            CHECK(VirtualFree(p,0,MEM_RELEASE));
        }
        {
            SYSTEM_INFO si{};GetSystemInfo(&si);const size_t page=si.dwPageSize;
            auto* memory=static_cast<unsigned char*>(VirtualAlloc(nullptr,page*4,MEM_RESERVE|MEM_COMMIT,PAGE_READWRITE));CHECK(memory);
            DWORD old=0;CHECK(VirtualProtect(memory+page,page,PAGE_READONLY|PAGE_GUARD,&old));
            CHECK(VirtualProtect(memory+page*2,page,PAGE_NOACCESS,&old));
            std::array<uintptr_t,16> addresses{};
            for(size_t i=0;i<addresses.size();++i)addresses[i]=reinterpret_cast<uintptr_t>(memory+(i%4)*page);
            {
                ts3vr::OwnedStockReadableRegions<64> owned_callback;
                ts3vr::prefetch_owned_stock_regions(owned_callback,addresses.data(),addresses.size(),36,true);
                auto query=[](const void* p,PMEMORY_BASIC_INFORMATION m,SIZE_T n){return VirtualQuery(p,m,n);};
                CHECK(owned_callback.readable(memory,36,query));
                CHECK(!owned_callback.readable(memory+page,36,query));
                CHECK(!owned_callback.readable(memory+page*2,36,query));
                CHECK(owned_callback.readable(memory+page*3,36,query));
                MEMORY_BASIC_INFORMATION guard{};CHECK(VirtualQuery(memory+page,&guard,sizeof(guard)));CHECK(guard.Protect&PAGE_GUARD);
            }
            CHECK(VirtualProtect(memory,page,PAGE_NOACCESS,&old));
            ts3vr::OwnedStockReadableRegions<64> next_callback;
            CHECK(!next_callback.readable(memory,36,[](const void* p,PMEMORY_BASIC_INFORMATION m,SIZE_T n){return VirtualQuery(p,m,n);}));
            // Returning from prefetch has joined all workers: immediately retire
            // the entire allocation, without any retained asynchronous reads.
            CHECK(VirtualFree(memory,0,MEM_RELEASE));
        }
        {
            SYSTEM_INFO si{};GetSystemInfo(&si);const size_t page=si.dwPageSize;
            auto* memory=static_cast<unsigned char*>(VirtualAlloc(nullptr,page*4,MEM_RESERVE|MEM_COMMIT,PAGE_READWRITE));CHECK(memory);
            DWORD old=0;CHECK(VirtualProtect(memory+page,page,PAGE_NOACCESS,&old));
            CHECK(VirtualProtect(memory+page*2,page,PAGE_READONLY,&old));
            unsigned queries=0;
            const auto query=[&](const void* p,PMEMORY_BASIC_INFORMATION m,SIZE_T n){++queries;return VirtualQuery(p,m,n);};
            {
                ts3vr::OwnedStockReadableRegions<2> batch;
                CHECK(batch.readable(memory,32,query));
                CHECK(batch.readable(memory+64,36,query)&&queries==1);
                CHECK(!batch.readable(memory+page-16,32,query));
                CHECK(!batch.readable(memory+page,4,query));
                CHECK(batch.readable(memory+page*2,36,query));
                CHECK(batch.readable(memory+page*3,36,query));
                // Capacity exhaustion changes query cost, never admission.
                CHECK(batch.readable(memory,36,query));
                CHECK(!batch.readable(nullptr,4,query));
                CHECK(!batch.readable(memory,0,query));
            }
            CHECK(VirtualProtect(memory,page,PAGE_NOACCESS,&old));
            ts3vr::OwnedStockReadableRegions<2> next_batch;
            CHECK(!next_batch.readable(memory,36,query));
            // A fresh read-only phase must reject a guard page without
            // touching it or consuming Stock's guard state.
            CHECK(VirtualProtect(memory+page*2,page,PAGE_READONLY|PAGE_GUARD,&old));
            ts3vr::OwnedStockReadableRegions<64> resource_read_phase;
            CHECK(!resource_read_phase.readable(memory+page*2,36,query));
            MEMORY_BASIC_INFORMATION protected_page{};CHECK(VirtualQuery(memory+page*2,&protected_page,sizeof(protected_page)));
            CHECK((protected_page.Protect&PAGE_GUARD)!=0);
            CHECK(VirtualFree(memory,0,MEM_RELEASE));
        }
        {
            SYSTEM_INFO si{};GetSystemInfo(&si);const size_t page=si.dwPageSize;
            auto* memory=static_cast<unsigned char*>(VirtualAlloc(nullptr,page*2,MEM_RESERVE|MEM_COMMIT,PAGE_READWRITE));CHECK(memory);
            wchar_t output[128]{};auto* text=reinterpret_cast<wchar_t*>(memory+page-4);
            text[0]=L'X';text[1]=0;DWORD old=0;CHECK(VirtualProtect(memory+page,page,PAGE_NOACCESS,&old));
            CHECK(ts3vr::copy_readable_utf16(text,output,128)==1&&output[0]==L'X'&&output[1]==0);
            CHECK(VirtualProtect(memory+page,page,PAGE_READWRITE,&old));
            text[0]=L'A';text[1]=L'B';text[2]=L'C';text[3]=0;CHECK(VirtualProtect(memory,page,PAGE_READONLY,&old));
            unsigned queries=0;const auto query=[&](const void* p,PMEMORY_BASIC_INFORMATION m,SIZE_T n){++queries;return VirtualQuery(p,m,n);};
            CHECK(ts3vr::copy_readable_utf16(text,output,128,query)==3&&queries==2&&output[2]==L'C'&&output[3]==0);
            CHECK(ts3vr::copy_readable_utf16(text,output,3)==2&&output[2]==0);
            CHECK(ts3vr::copy_readable_utf16(nullptr,output,128)==0&&output[0]==0);
            CHECK(VirtualFree(memory,0,MEM_RELEASE));
        }
        {
            using namespace ts3vr;
            UiBufferUpload buffer(32);std::vector<unsigned char> out;
            unsigned char first[16]{1,2,3,4},second[16]{9,8,7,6};unsigned unlocks=0;
            CHECK(!buffer.read(0,4,out));
            buffer.begin(0,16,first,D3DLOCK_DISCARD);CHECK(!buffer.read(0,4,out));
            CHECK(SUCCEEDED(buffer.end([&]{++unlocks;return S_OK;}))&&unlocks==1);
            CHECK(buffer.read(0,16,out)&&out[0]==1&&out[1]==2);CHECK(!buffer.read(16,4,out));
            buffer.begin(16,16,second,D3DLOCK_NOOVERWRITE);
            CHECK(SUCCEEDED(buffer.end([&]{++unlocks;return S_OK;})));
            CHECK(buffer.read(0,32,out)&&out[16]==9);
            buffer.begin(0,4,second,D3DLOCK_DISCARD);
            CHECK(SUCCEEDED(buffer.end([&]{++unlocks;return S_OK;})));
            CHECK(buffer.read(0,4,out)&&out[0]==9);CHECK(!buffer.read(4,4,out));
            buffer.begin(0,4,first,0);CHECK(FAILED(buffer.end([&]{++unlocks;return E_FAIL;})));
            CHECK(!buffer.read(0,4,out)&&unlocks==4);
            buffer.begin(0,4,first,0);CHECK(SUCCEEDED(buffer.end([&]{++unlocks;return S_OK;})));
            buffer.begin(0,4,second,D3DLOCK_READONLY);CHECK(buffer.read(0,4,out)&&out[0]==1);
            buffer.invalidate();CHECK(!buffer.read(0,4,out));
            bool fresh=false;
            buffer.begin(0,16,first,D3DLOCK_DISCARD,7);
            CHECK(!buffer.read(0,4,out,7,&fresh)&&!fresh);
            CHECK(SUCCEEDED(buffer.end([]{return S_OK;})));
            CHECK(buffer.read(0,16,out,7,&fresh)&&fresh);
            CHECK(buffer.read(0,4,out,7,&fresh)&&!fresh);
            CHECK(buffer.read(0,16,out,8,&fresh)&&!fresh);
            buffer.begin(16,16,second,D3DLOCK_NOOVERWRITE,8);
            CHECK(SUCCEEDED(buffer.end([]{return S_OK;})));
            CHECK(buffer.read(0,32,out,8,&fresh)&&!fresh); // older span is not this generation
            CHECK(buffer.read(16,16,out,8,&fresh)&&fresh);
            buffer.begin(16,4,first,0,9);
            CHECK(FAILED(buffer.end([]{return E_FAIL;})));
            CHECK(!buffer.read(16,4,out,9,&fresh)&&!fresh);
            buffer.invalidate();CHECK(!buffer.read(16,4,out,8,&fresh)&&!fresh);
            // Stock's own save/restore reads remain logical. Only D3D's actual
            // raster viewport is larger; restoring it never scales it twice.
            NativeWorldResolution::logical_width=1024;NativeWorldResolution::logical_height=768;
            NativeWorldResolution::width=1280;NativeWorldResolution::height=1400;
            const D3DVIEWPORT9 vp{0,0,1024,768,.1f,.9f};
            CHECK((NativeWorldResolution::dimensions(1280,1400,1,1792000,1024,768)==std::make_pair(1280u,1400u)));
            const auto bounded=NativeWorldResolution::dimensions(3840,4096,1,1792000,1024,768);
            CHECK(uint64_t(bounded.first)*bounded.second<=1792000&&bounded.first>=1024&&bounded.second>=768);
            CHECK((NativeWorldResolution::dimensions(1280,1400,.5f,0,1024,768)==std::make_pair(1024u,768u)));
            const auto physical=NativeWorldResolution::viewport(vp);
            CHECK(physical.Width==1280&&physical.Height==1400);
            const auto restored=NativeWorldResolution::logical_viewport(physical);
            CHECK(restored.Width==1024&&restored.Height==768&&restored.MinZ==vp.MinZ&&restored.MaxZ==vp.MaxZ);
            const RECT clip{120,93,705,541};const auto roundtrip=NativeWorldResolution::logical_rectangle(NativeWorldResolution::rectangle(clip));
            CHECK(roundtrip.left==clip.left&&roundtrip.top==clip.top&&roundtrip.right==clip.right&&roundtrip.bottom==clip.bottom);
            NativeWorldResolution::logical_width=NativeWorldResolution::logical_height=NativeWorldResolution::width=NativeWorldResolution::height=0;
        }
        {
            // Recorded Notification frame: the UI publication still describes
            // the open panel while this Present's background has slid 147px.
            // Every descendant retains its OWN layout offset to that anchor.
            using namespace ts3vr;
            const std::array<float,4> anchor{673,27,1023,123},uv{0,0,.685547f,.0908203f};
            CHECK(stock_owned_anchor_mesh({0,0,350,96},{0,0,.685547f,.0908203f},anchor,uv));
            CHECK(!stock_owned_anchor_mesh({0,0,276,71},{0,0,.685547f,.0908203f},anchor,uv));
            CHECK(!stock_owned_anchor_mesh({0,0,350,96},{.1f,0,.685547f,.0908203f},anchor,uv));
            CHECK(!stock_owned_anchor_mesh({0,0,350,INFINITY},{0,0,.685547f,.0908203f},anchor,uv));
            std::array<float,16> m{};m[0]=2.f/1024;m[5]=-2.f/768;m[10]=m[15]=1;
            m[12]=2.f*819.5f/1024-1;m[13]=1-2.f*26.5f/768;
            for(const auto& r:std::array<std::array<float,4>,5>{{
                anchor,{716,49,1004,177},{749,57,969,121},{679,51,733,105},{892,29,936,48}}}){
                const auto moved=stock_owned_draw_bounds(r,anchor,m,0,0,1024,768);
                CHECK(std::abs(moved[0]-r[0]-147)<.001f);CHECK(std::abs(moved[2]-r[2]-147)<.001f);
                CHECK(std::abs(moved[1]-r[1])<.001f);CHECK(std::abs(moved[3]-r[3])<.001f);
            }
            // Expanding back uses the new draw, not the previous animation pose.
            m[12]=2.f*672.5f/1024-1;
            const auto restored=stock_owned_draw_bounds(anchor,anchor,m,0,0,1024,768);
            for(unsigned i=0;i<4;++i)CHECK(std::abs(restored[i]-anchor[i])<.001f);
            const auto mid_glide_background=stock_owned_draw_bounds(anchor,anchor,
                [&]{auto moved=m;moved[12]=2.f*772.5f/1024-1;return moved;}(),0,0,1024,768);
            const std::array<float,4> mid_glide_chrome{772.5f,26.5f,1123.5f,176.5f};
            const auto stable=stock_owned_stationary_frame(mid_glide_chrome,anchor,mid_glide_background);
            CHECK(std::abs(stable[0]-672.5f)<.001f&&std::abs(stable[2]-1023.5f)<.001f);
            CHECK(std::abs(stable[2]-stable[0]-351.f)<.001f);
        }
        // Actual Smartphone hover: a 64px Stock drawable centered on a 40px
        // control. A neighboring control sharing the atlas is not its owner.
        CHECK(ts3vr::stock_centered_drawable_origin({453,262,493,302},64,64,440.5f,249.5f));
        CHECK(!ts3vr::stock_centered_drawable_origin({389,262,429,302},64,64,440.5f,249.5f));
        CHECK(!ts3vr::stock_centered_drawable_origin({453,262,493,302},40,40,440.5f,249.5f));
        {
            using namespace ts3vr;
            const UiVec origin{.4f,1.66f,-.3f};
            for(float yaw : {0.f,70.f,-105.f,180.f}){
                const auto flat=ui_euler(0,yaw,0);
                for(float pitch : {0.f,-50.f,34.f,90.f}){
                    const UiPose head{origin,ui_euler(pitch,yaw,0)};
                    const auto card=hand_panel_lesson_pose(head);
                    CHECK(ui_length(ui_rotate(ui_inverse(flat),card.p-origin)-UiVec{0,-.09161953f,-.67546797f})<.0001f);
                    CHECK(ui_length(ui_rotate(card.q,{0,0,1})-ui_rotate(flat,{0,0,1}))<.0001f);
                    for(bool left : {true,false}){
                        const auto side=hand_panel_side_start(head,left);
                        const auto delta=ui_rotate(ui_inverse(flat),side.p-origin);
                        CHECK(ui_length(delta-(left?UiVec{-.328345f,-.270430f,-.495020f}:UiVec{.35f,-.18f,-.85f}))<.0001f);
                        CHECK(std::abs(delta.y+(left?.270430f:.18f))<.0001f);
                        const auto normal=ui_rotate(side.q,{0,0,1});
                        CHECK(ui_dot(normal,ui_unit(origin-side.p))>.96f);
                        for(float edge : {-.13f,.13f}){
                            const auto corner=ui_rotate(ui_inverse(flat),side.p-origin+ui_rotate(side.q,{edge*(left?.80567855f:1.65f),0,0}));
                            CHECK((std::abs(corner.x)+.034f)<-(left?1.14f:.84f)*corner.z);
                        }
                    }
                    for(float half : {.244f,.6f}){
                        UiPanel catalog;
                        catalog.left=-half;catalog.bottom=-.10494f;
                        hand_panel_catalog_start(catalog,{origin,hand_panel_heading(head.q)});
                        const auto corner=catalog.pose.p+ui_rotate(catalog.pose.q,{catalog.left*catalog.scale,catalog.bottom*catalog.scale,0});
                        CHECK(ui_length(ui_rotate(ui_inverse(flat),catalog.pose.p-origin)-UiVec{0,-.408064f,-.500733f})<.0001f);
                CHECK(std::abs(catalog.scale-.49630165f)<.00001f);
                CHECK(ui_length(corner-origin)>.45f);
                    }
                    for(const auto anchor : {UiVec{.205f,.194f,-.58f},UiVec{0,-.51f,-.58f},UiVec{0,0,-1.05f}}){
                        const auto rot=ui_euler(0,-anchor.x*75.f,0);
                        const auto pose=hand_panel_default_pose(head,{anchor,rot});
                        CHECK(ui_length(ui_rotate(ui_inverse(flat),pose.p-origin)-anchor)<.0001f);
                        CHECK(ui_length(ui_rotate(pose.q,{0,0,1})-ui_rotate(flat,ui_rotate(rot,{0,0,1})))<.0001f);
                    }
                }
            }
        }
        if(argc>2 && std::string(argv[1])=="--wrist-picks"){
            using namespace ts3vr;
            // Replay measured Stock control rectangles on both wrist faces.
            std::ifstream in(argv[2]);std::string header;
            std::getline(in,header);
            std::vector<UiElement> controls;
            UiElement item{};
            while(in>>item.panel>>item.id>>item.x>>item.y>>item.width>>item.height)
                if(item.panel<2)controls.push_back(item);
            CHECK(controls.size()>=10);
            const auto dir=test_root/"wrist-picks";
            std::filesystem::create_directories(dir);
            const auto path=dir/"calibration.txt";
            SetEnvironmentVariableW(L"TS3VR_HAND_UI_CALIBRATION_FILE",path.c_str());
            std::ofstream(path.wstring()+L".panels")<<"TS3VR-PERSONAL-PANELS 1\n";
            hand_panel_set_head({0,1.7f,0},{});
            std::array<UiPanel,4> hands{};
            unsigned count=0;
            for(unsigned hand:{0u,1u})for(bool inner:{false,true})for(float roll:{-18.f,0.f,18.f}){
                const UiPose pose{{hand?.08f:-.08f,1.736f,-.313f},ui_euler(-8,hand?-12.f:12.f,roll)};
                for(unsigned i:{0u,1u}){
                    auto& d=hands[i];d.valid=true;d.hand=hand;d.scale=.552141905f;
                    d.back_valid[hand]=true;
                    d.dock=d.back[hand]=inner?hand_panel_inside(pose):pose;
                }
                hand_panel_publish(hands,controls,hand!=0);
                const auto& panel=hand_panels()[inner?1:0];
                CHECK(panel.valid && panel.hand==hand && !panel.detached);
                CHECK(hand_panel_front(panel.pose,{0,1.7f,0}));
                CHECK(!hand_panel_front(hand_panels()[inner?0:1].pose,{0,1.7f,0}));
                for(const auto& e:controls)if(e.panel==unsigned(inner)){
                    for(float offset:{-.3f,0.f,.3f}){
                        const float x=e.x+offset*e.width,y=e.y-offset*e.height;
                        auto ray=ui_compose(pose,{{x*panel.scale,y*panel.scale,.28f},{}});
                        float u=0,v=0,t=0;
                        CHECK(hand_panel_ray(panel,ray,u,v,t));
                        CHECK(std::abs(t-.28f)<.00001f);
                        CHECK(hand_panel_element_at(e.panel,u/panel.scale,v/panel.scale,true)==e.id);
                        ++count;
                    }
                }
            }
            std::cout<<controls.size()<<" controls, "<<count<<" ray checks passed\n";
            return 0;
        }
        if(argc>1 && std::string(argv[1])=="--palm-grip"){
            using namespace ts3vr;
            const auto dir=test_root/"palm-grip";
            std::filesystem::create_directories(dir);
            const auto path=dir/"calibration.txt";
            SetEnvironmentVariableW(L"TS3VR_HAND_UI_CALIBRATION_FILE",path.c_str());
            std::ofstream(path.wstring()+L".panels")<<"TS3VR-PERSONAL-PANELS 1\n";
            hand_panel_set_head({0,1,0},{});
            OpenXRControllerSnapshot sample{};
            sample.sample_complete=sample.session_focused=true;sample.reference_space_generation=1;
            for(auto& h:sample.hands){
                h.aim.action_active=h.grip.action_active=true;
                h.aim.position_tracked=h.aim.orientation_tracked=true;
                h.grip.position_tracked=h.grip.orientation_tracked=true;
                h.aim.position_y=h.grip.position_y=1;
            }
            // Invert the controller's lateral axis but keep Aim and the
            // fingers pointing across the chest, as in a real wrist roll.
            for(unsigned hand:{0u,1u}){
                const auto basis=hand_ui_surface_basis(hand,0);
                auto h=sample.hands[hand];
                const auto frame=[&](float roll){
                    auto aim=ui_euler(0,hand?90.f:-90.f,0);
                    h.aim.orientation_y=aim.y;h.aim.orientation_w=aim.w;
                    auto q=ui_mul(aim,ui_euler(0,0,roll));
                    h.grip.orientation_x=q.x;h.grip.orientation_y=q.y;
                    h.grip.orientation_z=q.z;h.grip.orientation_w=q.w;
                    auto wrist=hand_ui_attachment_pose(h,0);
                    return ui_compose(wrist,{hand_ui_attachment_offset(hand,0,1)+UiVec{0,0,.05f},
                        ui_mul({basis[0],basis[1],basis[2],basis[3]},ui_euler(0,0,hand?30.f:-30.f))});
                };
                const auto outer=frame(0),inner=hand_panel_inside(frame(180));
                for(auto axis:{UiVec{0,1,0},UiVec{1,0,0},UiVec{0,0,1}})
                    CHECK(ui_length(ui_rotate(outer.q,axis)-ui_rotate(inner.q,axis))<.00001f);
                CHECK(std::abs(ui_length(inner.p-outer.p)-.022f)<.00001f);
            }
            god_world_info_hand=1;
            std::array<UiPanel,4> hands{};
            for(auto& p:hands){
                p.left=p.bottom=-.10f;p.right=p.top=.10f;
                p.hand=0;p.back_valid[0]=true;
            }
            hands[0].valid=hands[1].valid=true;
            const auto step=[&](bool palm,bool world=false){
                for(auto& p:hands){
                    p.back[0]={{0,1,-.5f},palm?UiQuat{1,0,0,0}:UiQuat{}};
                    p.dock=p.back[0];
                }
                hand_panel_publish(hands,{{0,42,0,0,.05f,.05f},{1,43,0,0,.05f,.05f}},false);
                ++sample.sequence;hand_panel_update(sample,world);
            };
            auto& left=sample.hands[0];auto& right=sample.hands[1];
            for(bool palm:{false,true,false,true}){
                step(palm);
                CHECK(hand_panel_pointers()[0].panel_id<0);
                CHECK(hand_panel_pointers()[1].panel_id==int(palm));
            }
            // Even with the other grip exactly on the rim, holding the
            // anchor for locomotion must not tear the palm panel off.
            const auto& mode=hand_panels()[1];
            right.grip.position_x=.095f*mode.scale;right.grip.position_z=mode.pose.p.z;
            left.grip_pressed=right.grip_pressed=true;step(true);
            CHECK(mode.owner<0 && !mode.detached && !hand_panel_blocks_input(0));
            left.grip_pressed=false;step(true,true);
            CHECK(mode.owner<0 && !mode.detached && !hand_panel_touch_intent(1));
            right.grip_pressed=false;step(true);
            right.grip_pressed=true;step(true);
            CHECK(mode.owner==1 && mode.detached && hand_panel_blocks_input(1));
            // Move away from both faces and release into free space.
            right.grip.position_x=.55f;
            for(unsigned frame=0;frame<350;++frame)step(true);
            right.grip_pressed=false;step(true);
            CHECK(mode.detached && mode.owner<0 && mode.placing);
            CHECK(!hand_panels()[0].detached);
            std::ifstream saved(path.wstring()+L".panels");
            const std::string contents((std::istreambuf_iterator<char>(saved)),{});
            CHECK(contents.find("\n1 1 ")!=std::string::npos);
            CHECK(contents.find("palm 1 ")==std::string::npos);
            std::cout<<"wrist roll, input isolation and physical release passed\n";
            return 0;
        }
        if(argc>2 && std::string(argv[1])=="--palm-start"){
            using namespace ts3vr;
            const auto dir=test_root/"palm-start";
            std::filesystem::create_directories(dir);
            const auto path=dir/"calibration.txt";
            SetEnvironmentVariableW(L"TS3VR_HAND_UI_CALIBRATION_FILE",path.c_str());
            const auto layout=path.wstring()+L".panels";
            const std::string scenario=argv[2];
            const bool free=scenario=="free",back=scenario=="back",right=scenario=="right",mirror=scenario=="mirror";
            CHECK(free||back||right||mirror||scenario=="profile"||scenario=="fresh");
            if(scenario=="profile"){
                CHECK(argc==4);
                std::filesystem::copy_file(argv[3],layout,std::filesystem::copy_options::overwrite_existing);
            }else{
                std::ofstream out(layout);out<<"TS3VR-PERSONAL-PANELS 1\n";
                if(free)out<<"1 1 .3 -.2 -.6 0 0 0 1 .74 0\n";
                if(back||right)out<<"1 0 0 0 0 0 0 0 1 .66 0\n"<<(back?"back":"palm")<<" 1 1\n";
            }
            const unsigned side=(mirror||right||back)?1u:0u;
            const UiVec eye{0,1,0};
            hand_panel_set_head(eye,{});
            std::array<UiPanel,4> hands{};
            for(unsigned i:{0u,1u}){
                auto& p=hands[i];p.valid=true;p.hand=unsigned(mirror);
                for(unsigned j:{0u,1u}){
                    p.back_valid[j]=true;
                    p.back[j]={{j?.12f:-.12f,1,-.43f},{}};
                }
                p.dock=p.back[p.hand];
            }
            const auto update=[&](){hand_panel_publish(hands,{{1,42,0,0,.06f,.06f}},mirror);};
            update();
            const auto& mode=hand_panels()[1];
            CHECK(mode.valid && mode.detached==free);
            CHECK(std::abs(mode.scale-(free?.74f:(back||right)?.66f:.80567855f))<.000001f);
            if(free){
                CHECK(ui_length(mode.pose.p-UiVec{.3f,.8f,-.6f})<.00001f);
            }else{
                CHECK(mode.hand==side && mode.palm_side==!back);
                CHECK(!hand_panels()[0].palm_side && !hand_panels()[0].detached);
                for(int degree=-180;degree<=180;degree+=3){
                    auto& wrist=hands[1].back[side];
                    wrist.q=ui_euler(0,float(degree),0);
                    update();
                    CHECK(mode.valid && mode.hand==side && !mode.detached);
                    const auto a=hand_panel_inside(wrist);
                    CHECK(ui_length(mode.pose.p-(back?wrist:a).p)<.00001f);
                    CHECK(ui_length(ui_rotate(a.q,{1,0,0})-ui_rotate(wrist.q,{1,0,0}))<.00001f);
                    CHECK(ui_length(ui_rotate(a.q,{0,0,1})+ui_rotate(wrist.q,{0,0,1}))<.00001f);
                    CHECK(!(hand_panel_front(wrist,eye)&&hand_panel_front(a,eye)));
                    if(degree==0)CHECK(hand_panel_front(mode.pose,eye)==back);
                    if(degree==180)CHECK(hand_panel_front(mode.pose,eye)==!back);
                }
            }
            hands[1].back_valid[side]=false;update();
            CHECK(mode.valid==free);
            hands[1].back_valid[side]=true;update();
            CHECK(mode.valid && mode.detached==free);
            std::cout<<"wrist placement passed: "<<scenario<<"\n";
            return 0;
        }
        if(argc>1&&(std::string(argv[1])=="--hand-docks"||std::string(argv[1])=="--palm-docks")){
            const bool inner=std::string(argv[1])=="--palm-docks";
            using namespace ts3vr;
            const auto dir=test_root/"hand-docks";
            std::filesystem::create_directories(dir);
            const auto path=dir/"calibration.txt";
            SetEnvironmentVariableW(L"TS3VR_HAND_UI_CALIBRATION_FILE",path.c_str());
            std::ofstream(path.wstring()+L".panels")<<"TS3VR-PERSONAL-PANELS 1\n";
            hand_panel_set_head({0,1,0},{});
            std::array<UiPanel,4> docks{};
            OpenXRControllerSnapshot s{};
            s.sample_complete=s.session_focused=true;s.reference_space_generation=1;
            for(auto& h:s.hands){
                h.aim.action_active=h.grip.action_active=true;
                h.aim.position_tracked=h.aim.orientation_tracked=true;
                h.grip.position_tracked=h.grip.orientation_tracked=true;
                h.aim.position_x=h.grip.position_x=-1;
            }
            UiPanel queue{};
            const auto publish=[&](){
                hand_panel_publish(docks,{{0,42,0,0,.05f,.05f},{1,43,0,0,.05f,.05f}},false);
                hand_panel_publish_personal(hand_panel_queue,queue);
            };
            const auto step=[&](){++s.sequence;hand_panel_update(s);};
            for(unsigned id:{0u,1u,hand_panel_queue}){
                UiPanel& base=id==hand_panel_queue?queue:docks[id];base.valid=true;base.hand=0;
                base.pose.p={0,1,-.5f};base.dock=base.pose;
                base.back[0]=base.back[1]=inner?hand_panel_inside(base.pose):base.pose;
                base.back_valid[0]=base.back_valid[1]=true;
                base.left=base.bottom=-.10f;base.right=base.top=.10f;
                publish();step();
                for(unsigned dest:{1u,0u}){
                    const float scale=dest?1.37f:.73f;
                    auto& p=const_cast<UiPanel&>(hand_panels()[id]);
                    // Start with an already resized free panel. Both back poses
                    // are in range; only the hand opposite the grip may receive it.
                    p.pose=base.pose;p.detached=true;p.placing=p.docking=false;p.scale=scale;
                    auto& hand=s.hands[dest^1u];
                    hand.grip.position_x=hand.aim.position_x=.095f*scale;
                    hand.grip.position_y=hand.aim.position_y=1;
                    hand.grip.position_z=-.5f;step();
                    hand.grip_pressed=true;step();
                    CHECK(p.owner==int(dest^1u));
                    UiPose preview{};
                    CHECK(hand_panel_dock_proximity(id,&preview)>0);
                    CHECK(hand_panel_front(preview,{0,1,0}));
                    hand.grip_pressed=false;step();
                    CHECK(!p.detached&&p.hand==dest && p.palm_side==inner);
                    CHECK(ui_length(preview.p-p.dock.p)<.00001f);
                    std::ifstream records(path.wstring()+L".panels");
                    const std::string text((std::istreambuf_iterator<char>(records)),{});
                    CHECK(text.find((inner?"palm ":"back ")+std::to_string(id)+" "+std::to_string(dest))!=std::string::npos);
                    hand.grip.position_x=hand.aim.position_x=-1;
                    if(id!=hand_panel_queue){
                        const auto rest=base.back[dest];
                        base.back[dest].p.x+=.18f;
                        base.back[dest].q=ui_mul(rest.q,ui_euler(36,0,0));
                        publish();step();
                        CHECK(ui_length(p.pose.p-p.dock.p)<.00001f);
                        CHECK(std::abs(ui_mul(ui_inverse(p.pose.q),p.dock.q).w)>.99999f);
                        base.back[dest]=rest;
                    }
                    if(id==hand_panel_queue){
                        publish();step();
                        const auto x=p.pose.p.x;
                        base.back[dest].p.x+=.12f;
                        publish();step();
                        CHECK(std::abs(p.pose.p.x-x-.12f)<.00001f);
                        base.back[dest].p.x-=.12f;
                    }
                    for(unsigned j=0;j<20;++j){publish();step();}
                    CHECK(p.valid&&p.hand==dest&&!p.detached);
                    CHECK(std::abs(p.scale-scale)<.00001f);
                    if(id==hand_panel_queue){
                        hand_panel_publish_personal(id,{});
                        CHECK(!p.valid);
                        publish();step();
                        CHECK(p.valid && !p.detached && p.hand==dest && p.dock_hand==int(dest));
                        CHECK(std::abs(p.scale-scale)<.00001f);
                        std::ifstream saved(path.wstring()+L".panels");
                        const std::string contents((std::istreambuf_iterator<char>(saved)),{});
                        CHECK(contents.find((inner?"palm 22 ":"back 22 ")+std::to_string(dest))!=std::string::npos);
                    }
                }
                // No controls in the frame disables input even if both hands remain tracked.
                base.valid=base.input_enabled=false;publish();step();
                CHECK(!hand_panels()[id].valid);
            }
            std::cout<<"dock checks passed on "<<(inner?"both palms":"both backs")<<" for time, mode and queue panels\n";
            return 0;
        }
        if(argc>1 && std::string(argv[1])=="--queue-drag"){
            using namespace ts3vr;
            const auto dir=test_root/"queue-drag";
            std::filesystem::create_directories(dir);
            const auto path=dir/"calibration.txt";
            SetEnvironmentVariableW(L"TS3VR_HAND_UI_CALIBRATION_FILE",path.c_str());
            hand_panel_set_head({0,0,0},{});
            std::array<UiPanel,4> hands{};
            auto& time=hands[0];
            time.valid=true;time.hand=0;time.scale=1;
            time.left=time.bottom=-.1f;time.right=time.top=.1f;
            time.pose.p={0,0,-.5f};time.dock=time.back[0]=time.pose;time.back_valid[0]=true;
            UiPanel row{};
            row.valid=true;row.detached=true;row.hand=2;
            row.left=-.014f;row.right=.11f;row.bottom=-.08f;row.top=.014f;
            row.back[0]=time.pose;row.back_valid[0]=true;
            OpenXRControllerSnapshot sample;
            sample.sample_complete=sample.session_focused=true;sample.reference_space_generation=99;
            for(auto& h:sample.hands){
                h.aim.action_active=h.grip.action_active=true;
                h.aim.position_tracked=h.aim.orientation_tracked=h.grip.position_tracked=h.grip.orientation_tracked=true;
                h.grip.position_z=-.48f;
            }
            sample.hands[0].aim.position_x=sample.hands[0].grip.position_x=-1;
            auto& palm=sample.hands[1];
            auto& editing=hand_ui_calibration_edit();editing={};
            const auto& clock=hand_panels()[0];
            const auto& q=hand_panels()[hand_panel_queue];
            const auto step=[&](float x,bool grip,bool action){
                palm.grip.position_x=palm.aim.position_x=x;palm.grip_pressed=grip;
                hand_panel_publish(hands,{},false);
                hand_panel_publish_personal(hand_panel_queue,action?row:UiPanel{});
                ++sample.sequence;hand_panel_update(sample);
                CHECK(clock.valid && q.valid==action);
                if(grip)CHECK(clock.owner==1 && clock.detached);
                if(action && clock.detached){
                    CHECK(q.detached && q.owner<0);
                    const auto p=ui_relative(clock.pose,q.pose).p;
                    CHECK(std::abs(p.x+.04012f*q.scale)<.00001f);
                    CHECK(std::abs(p.y+q.bottom*q.scale-clock.top*clock.scale-.012f)<.00001f);
                    CHECK(std::abs(p.z)<.00001f);
                }
            };
            step(.095f,false,true);
            step(.095f,true,true);
            step(.235f,true,true);
            step(.285f,true,false);
            row.back_valid[0]=false;
            // Consecutive samples may share a tick. Exercise the built-in grip smoothing.
            for(int tick=0;tick<100;++tick)step(.345f,true,true);
            CHECK(clock.pose.p.x>.10f);
            step(.345f,false,true);
            CHECK(clock.owner<0 && clock.detached);
            step(.345f,false,false);
            step(.345f,false,true);
            std::cout<<"queue follows the clock across empty frames and release\n";
            return 0;
        }
        if(argc>2 && std::string(argv[1])=="--queue-start"){
            using namespace ts3vr;
            const std::string scenario=argv[2];
            const bool free=scenario=="free",right=scenario=="right";
            const bool mirrored=scenario=="mirror",clock_right=scenario=="clock-right";
            const bool profile=scenario=="profile";
            CHECK(free||right||mirrored||clock_right||profile||scenario=="fresh");
            const auto dir=test_root/"queue-start";
            std::filesystem::create_directories(dir);
            const auto path=dir/"calibration.txt";
            SetEnvironmentVariableW(L"TS3VR_HAND_UI_CALIBRATION_FILE",path.c_str());
            const auto layout=path.wstring()+L".panels";
            if(profile){
                CHECK(argc==4);
                std::filesystem::copy_file(argv[3],layout,std::filesystem::copy_options::overwrite_existing);
            }else if(free||right||clock_right){
                std::ofstream out(layout);
                out<<"TS3VR-PERSONAL-PANELS 1\n";
                if(free)out<<"22 1 -.24 .1 -.52 0 0 0 1 .83 0\n";
                if(right)out<<"22 0 0 0 0 0 0 0 1 .63 0\nback 22 1\n";
                if(clock_right)out<<"0 0 0 0 0 0 0 0 1 .55 0\nback 0 1\n";
            }
            hand_panel_set_head({0,1.6f,0},{});
            std::array<UiPanel,4> hands{};
            auto& time=hands[0];time.valid=true;time.hand=mirrored?1u:0u;
            time.back[0].p={-.2f,1.f,-.3f};time.back[1].p={.2f,1.f,-.3f};
            time.back_valid[0]=time.back_valid[1]=true;
            time.pose=time.dock=time.back[time.hand];
            hand_panel_publish(hands,{},mirrored);
            const auto wrist=mirrored||right||clock_right?1u:0u;
            const auto& clock=hand_panels()[0];
            CHECK(clock.hand==unsigned(mirrored||clock_right) && !clock.detached);
            UiPanel row{};row.valid=true;row.detached=true;row.hand=2;
            row.left=-.014f;row.right=.11f;row.bottom=-.08f;row.top=.014f;
            for(unsigned i=0;i<2;++i){row.back[i]=time.back[i];row.back_valid[i]=true;}
            hand_panel_publish_personal(hand_panel_queue,row);
            const auto& q=hand_panels()[hand_panel_queue];
            CHECK(q.valid && q.detached==free);
            CHECK(std::abs(q.scale-(free?.83f:right?.63f:.406015188f))<.000001f);
            const auto first=q.pose;
            if(free){
                CHECK(ui_length(first.p-UiVec{-.24f,1.7f,-.52f})<.00001f);
            }else{
                CHECK(q.hand==wrist && q.dock_hand==int(wrist));
                if(!right){
                    const float gap=first.p.y+q.bottom*q.scale-(clock.pose.p.y+clock.top*clock.scale);
                    CHECK(std::abs(gap-.012f)<.00001f);
                }
            }
            hand_panel_publish_personal(hand_panel_queue,{});
            CHECK(!q.valid && clock.valid);
            row.back[wrist].p.x+=.18f;
            hand_panel_publish_personal(hand_panel_queue,row);
            CHECK(q.valid && q.detached==free);
            CHECK(std::abs(q.pose.p.x-first.p.x-(free?0.f:.18f))<.00001f);
            row.back_valid[wrist]=false;
            hand_panel_publish_personal(hand_panel_queue,row);
            CHECK(q.valid==free);
            row.back_valid[wrist]=true;
            hand_panel_publish_personal(hand_panel_queue,row);
            CHECK(q.valid && q.detached==free);
            std::cout<<"queue first action / empty / reacquire passed "<<scenario<<"\n";
            return 0;
        }
        if(argc>1&&std::string(argv[1])=="--panel-start"){
            using namespace ts3vr;
            const auto dir=test_root/"panel-start";
            std::filesystem::create_directories(dir);
            const auto path=dir/"calibration.txt";
            SetEnvironmentVariableW(L"TS3VR_HAND_UI_CALIBRATION_FILE",path.c_str());
            std::ofstream(path.wstring()+L".panels")<<"TS3VR-PERSONAL-PANELS 1\n";
            const UiPose head{{.4f,1.6f,.2f},ui_euler(-15,68,0)};
            hand_panel_set_head(head.p,head.q);
            std::array<UiPanel,4> hands{};
            for(auto& panel:hands)panel.valid=true;
            hands[1].back_valid[0]=true;
            hand_panel_publish(hands,{},false);
            for(unsigned id=0;id<4;++id){
                const auto& p=hand_panels()[id];
                CHECK(p.valid&&p.detached==(id==3));
                if(id==1)CHECK(p.palm_side && p.hand==0 && std::abs(p.scale-.80567855f)<.00001f);
                if(p.detached)CHECK(ui_length(p.pose.p-hand_panel_side_start(head,id==1).p)<.00001f);
            }
            const auto fixed=hand_panels()[1].pose;
            hand_panel_set_head(head.p,ui_euler(0,-30,0));
            hand_panel_publish(hands,{},false);
            CHECK(ui_length(fixed.p-hand_panels()[1].pose.p)<.00001f);
            hand_panel_save_context(L"fresh",nullptr,0,1);
            const auto first_open=[&](unsigned slot){
                UiPanel p;p.valid=true;p.scale=.85f;
                p.pose=hand_panel_default_pose(head,{{.01f*slot,-.11f,-1.05f},{}});
                hand_panel_publish_personal(slot,p);
                const auto& placed=hand_panels()[slot];
                CHECK(placed.valid&&placed.detached&&placed.scale==p.scale);
                CHECK(ui_length(placed.pose.p-p.pose.p)<.00001f&&placed.curvature==0);
                p.pose.p.x+=.5f;
                hand_panel_publish_personal(slot,p);
                CHECK(std::abs(placed.pose.p.x+.5f-p.pose.p.x)<.00001f);
            };
            for(unsigned slot=4;slot<hand_panel_editor_first;++slot)first_open(slot);
            UiPanel actions{};
            actions.valid=true;actions.detached=true;actions.hand=2;
            actions.left=-.014f;actions.right=.09424f;actions.bottom=-.0907f;actions.top=.014f;
            actions.back[0].p={-.2f,1.f,-.3f};actions.back_valid[0]=true;
            hand_panel_publish_personal(hand_panel_queue,actions);
            const auto prior_queue=hand_panels()[hand_panel_queue];
            CHECK(prior_queue.valid && !prior_queue.detached && prior_queue.hand==0);
            CHECK(std::abs(prior_queue.scale-.406015188f)<.000001f);
            const float first_center=(prior_queue.left+prior_queue.right)*.5f*prior_queue.scale;
            CHECK(std::abs(prior_queue.pose.p.x+first_center-actions.back[0].p.x)<.00001f);
            CHECK(std::abs(prior_queue.pose.p.y+prior_queue.bottom*prior_queue.scale-
                           (actions.back[0].p.y+hands[0].top*hands[0].scale+.012f))<.00001f);
            // An empty row hides without losing its hand. Additional tiles on
            // the right leave the first action and gap above the clock stable.
            hand_panel_publish_personal(hand_panel_queue,{});
            CHECK(!hand_panels()[hand_panel_queue].valid);
            auto more=actions;
            more.right+=.24f;more.pose.p.x+=.30f;
            hand_panel_publish_personal(hand_panel_queue,more);
            const auto& queue=hand_panels()[hand_panel_queue];
            CHECK(queue.valid&&!queue.detached&&queue.hand==0&&queue.input_enabled);
            CHECK(queue.right==more.right&&queue.bottom==more.bottom);
            CHECK(queue.left==prior_queue.left&&queue.top==prior_queue.top);
            CHECK(ui_length(queue.pose.p-prior_queue.pose.p)<.00001f);
            CHECK(!queue.pinned);
            for(auto scope : {HandPanelScope::Town,HandPanelScope::Cas,HandPanelScope::Entry}){
                hand_panel_reset_editor_workspace(scope);
                CHECK(!hand_panels()[hand_panel_queue].valid);
                for(unsigned slot=hand_panel_editor_first;slot<=hand_panel_keyboard;++slot)first_open(slot);
            }
            hand_panel_reset_editor_workspace(HandPanelScope::Gameplay);
            hand_panel_publish_personal(hand_panel_queue,more);
            CHECK(queue.valid&&!queue.detached&&queue.hand==0&&queue.input_enabled);
            CHECK(ui_length(queue.pose.p-prior_queue.pose.p)<.00001f);
            CHECK(queue.scale==prior_queue.scale);
            CHECK(!std::filesystem::exists(dir/"save-panels"));
            std::cout<<"panel first placement, head turn, inventories and both editor scopes passed\n";
            return 0;
        }
        if(argc>1&&std::string(argv[1])=="--save-isolation"){
            using namespace ts3vr;
            const auto dir=test_root/"save-isolation";
            std::filesystem::create_directories(dir/"save-panels");
            const auto calibration=dir/"calibration.txt";
            SetEnvironmentVariableW(L"TS3VR_HAND_UI_CALIBRATION_FILE",calibration.c_str());
            const auto sidecar=[&](const std::wstring& id){uint64_t hash=14695981039346656037ull;for(auto c:id){hash^=uint16_t(c);hash*=1099511628211ull;}return dir/"save-panels"/(std::to_wstring(hash)+L".panels");};
            const auto seed=[&](const wchar_t* id,float x){std::ofstream f(sidecar(id));f<<"TS3VR-SAVE-PANELS 1\n7 "<<x<<" 0 -1 0 0 0 1 1 0\n";};
            seed(L"isolated-A",.2f);seed(L"isolated-B",-.3f);
            hand_panel_set_head({0,1.7f,0});UiPanel p;p.valid=true;p.pose.p={0,1.7f,-1};
            hand_panel_save_context(L"isolated-A",nullptr,0,1);hand_panel_publish_personal(7,p);
            CHECK(std::abs(hand_panels()[7].pose.p.x-.2f)<1e-6f);
            const auto untouched=std::filesystem::last_write_time(sidecar(L"isolated-A"));
            hand_panel_save_context(L"isolated-A",L"isolated-A",0,1);
            CHECK(std::filesystem::last_write_time(sidecar(L"isolated-A"))==untouched);
            hand_panel_save_context(L"isolated-B",nullptr,0,2);hand_panel_publish_personal(7,p);
            CHECK(std::abs(hand_panels()[7].pose.p.x+.3f)<1e-6f);
            hand_panel_save_context(L"isolated-B",L"isolated-B",1,2);
            CHECK(std::filesystem::last_write_time(sidecar(L"isolated-A"))==untouched);
            hand_panel_save_context(L"isolated-A",nullptr,1,3);hand_panel_publish_personal(7,p);
            CHECK(std::abs(hand_panels()[7].pose.p.x-.2f)<1e-6f);
            hand_panel_save_context(L"isolated-new",nullptr,1,4);hand_panel_publish_personal(7,p);
            CHECK(!std::filesystem::exists(sidecar(L"isolated-new")));
            CHECK(std::abs(hand_panels()[7].pose.p.x)<1e-6f);
            CHECK(!std::filesystem::exists(calibration.wstring()+L".panels"));
            std::cout<<"save identity A/B/session/no-receipt/no-global-fallback tests passed; synthetic identities only\n";
            return 0;
        }
        {
            using namespace ts3vr;
            CHECK(ui_length(hand_panel_release_travel({0,0,-.3f},{0,0,-.3f},10))==0);
            CHECK(ui_length(hand_panel_release_travel({0,0,-2.4f},{0,0,0},10))==0);
            CHECK(ui_length(hand_panel_release_travel({0,0,-2.4f},{0,0,2.4f},10))==0);
            CHECK(ui_length(hand_panel_release_travel({0,0,-2.4f},{0,0,-2.4f},250))==0);
            CHECK(ui_length(hand_panel_release_travel({0,0,-.84f},{0,0,-.81f},78))>.04f);
            const auto tail=hand_panel_release_travel({0,0,-2.4f},{0,0,-2.4f},10);
            CHECK(tail.z<-.10f&&ui_length(tail)<=.120001f);
            CHECK(ui_length(hand_panel_release_travel({0,0,-.45f},{0,0,-.45f},10))<.001f);
            // Same real duration at 30/90/144 Hz yields the same final position.
            float endpoints[3]{};int n=0;
            for(int hz:{30,90,144}){float pos=0;for(int i=0;i<hz;++i)pos+=(tail.z-pos)*hand_panel_release_blend(1.f/hz);endpoints[n++]=pos;}
            CHECK(std::abs(endpoints[0]-endpoints[1])<1e-5f&&std::abs(endpoints[1]-endpoints[2])<1e-5f);
            CHECK(std::abs(endpoints[1]-tail.z)<.0001f);
            SpatialPieInputPlane plane{};plane.pose.q={};
            CHECK(spatial_pie_contains(plane,{0,.1f,.1f}));
            UiVec target{};
            plane.pose.p={0,0,-1.2f};
            CHECK(!pie_uses_stick({.12f,-.11f,0}) && pie_uses_stick({0,.45f,0}));
            SpatialPieFacing follow;
            follow.physical_hand_angles=true;
            follow.follow_viewer=true;
            const UiVec center{0,1,-.01f},lean{.32f,1.7f,.06f};
            follow.begin(center,{0,1.7f,0},0,{});
            UiQuat facingAfter{};
            for(int i=0;i<80;i++)facingAfter=follow.update(center,lean,{},.015f);
            CHECK(ui_dot(ui_rotate(facingAfter,{0,0,1}),ui_unit(lean-center))>.999f);
            CHECK(spatial_pie_ray_contact(plane,{{0,0,0},{}},2.f,target));
            CHECK(ui_length(target-plane.pose.p)<.0001f);
            CHECK(!spatial_pie_ray_contact(plane,{{0,0,0},{}},1.f,target));
            CHECK(!spatial_pie_ray_contact(plane,{{0,0,0},ui_euler(0,180,0)},2.f,target));
            plane.interaction_scale=.75f;
            CHECK(!spatial_pie_contains(plane,plane.pose.p+UiVec{.25f,0,0}));
            CHECK(spatial_pie_contains(plane,plane.pose.p+UiVec{.20f,0,0}));
            plane.interaction_scale=1.f;plane.pose.p={};
            for(auto point:{UiVec{.4f,0,0},UiVec{0,.4f,0},UiVec{0,-.4f,0},UiVec{0,0,.3f},UiVec{0,0,-.3f}})
                CHECK(!spatial_pie_contains(plane,point));
            plane={1,{{.1f,1.5f,-.3f},ui_euler(4,22,0)},500,400,1000,1000};
            plane.visible_regions_only=true;plane.region_count=2;
            plane.regions[0]={450,370,550,410};plane.regions[1]={495,300,525,325};
            const auto at=[&](float x,float y){return plane.pose.p+ui_rotate(plane.pose.q,{(x-500)/1000,(400-y)/1000,0});};
            plane.visible_regions_only=false;
            CHECK(spatial_pie_contains(plane,at(500,350)));
            CHECK(!spatial_pie_over_option(plane,at(500,350)));
            CHECK(spatial_pie_over_option(plane,at(510,310)));
            CHECK(spatial_pie_over_option(plane,at(502,390)));
            plane.visible_regions_only=true;
            for(float x=442.25f;x<=558;x+=.5f)CHECK(spatial_pie_contains(plane,at(x,390))==(x>=450&&x<=550));
            CHECK(!spatial_pie_contains(plane,at(449,390))); // no enlarged option or hand radius
            CHECK(spatial_pie_contains(plane,at(510,310)));
            plane.region_count=0;CHECK(!spatial_pie_contains(plane,at(510,310))); // never retain last source
        }
        {
            using namespace ts3vr;
            SpatialPieInputPlane plane{};plane.pixels_x=plane.pixels_y=1000;
            plane.visible_regions_only=true;plane.region_count=1;plane.regions[0]={50,-30,90,30};
            UiVec hit{};
            CHECK(spatial_pie_triangle_contact(plane,{{{.04f,0,-.01f},{.10f,0,.01f},{.10f,.02f,-.01f}}},hit));
            CHECK(hit.x>=.05f&&hit.x<=.09f&&std::abs(hit.z)<1e-6f);
            // The same visible silhouette entirely in front of the plane is not contact.
            CHECK(!spatial_pie_triangle_contact(plane,{{{.04f,0,.01f},{.10f,0,.02f},{.10f,.02f,.01f}}},hit));
            for(float x=.02f;x<.12f;x+=.001f){
                const std::array<UiVec,3> finger{{{x,0,-.01f},{x,0,.01f},{x,.01f,0}}};
                CHECK(spatial_pie_triangle_contact(plane,finger,hit)==(x>=.05f&&x<=.09f));
            }
            plane.region_count=0;CHECK(!spatial_pie_triangle_contact(plane,{{{.06f,0,-.01f},{.08f,0,.01f},{.08f,.02f,-.01f}}},hit));
        }
        {
            using namespace ts3vr;
            OpenXRControllerSnapshot s{};s.reference_space_generation=1;
            for(auto& h:s.hands){h.grip.action_active=h.grip.position_tracked=true;h.grip.position_y=1.2f;h.grip.position_z=-.5f;}
            s.hands[0].grip.position_x=-.25f;s.hands[1].grip.position_x=.25f;
            ScaleHudPose hud;const UiVec head{0,1.7f,0};hud.update(s,head,.016f);
            CHECK(hud.valid&&std::abs(hud.anchor.x)<.0001f&&std::abs(hud.anchor.z+.5f)<.0001f);
            CHECK(ui_length(hud.center-UiVec{0,1.23535534f,-.606066f})<.0001f);
            const auto first=hud;
            // Wrist rotation / grip button have no influence on the instrument.
            for(auto& h:s.hands){h.grip_pressed=true;h.grip.orientation_x=.8f;}
            ++s.sequence;hud.update(s,head,.016f);CHECK(ui_length(hud.right-first.right)<.0001f);
            CHECK(ui_length(hud.center-first.center)<.0001f);
            for(auto& h:s.hands){h.grip.orientation_x=0;h.grip.orientation_w=1;}
            s.hands[1].grip.position_z=-.9f;
            for(int i=0;i<60;++i){++s.sequence;hud.update(s,head,.016f);}
            CHECK(hud.center.z<first.center.z-.15f&&hud.right.z<-.2f);
            CHECK(std::abs(ScaleHudPose::dot(hud.right,hud.up))<.0001f);
            CHECK(std::abs(ui_length(hud.up)-1)<.0001f);
            // Vertical stacking must not roll the HUD or turn its front away.
            s.hands[1].grip.position_y=2.1f;
            for(int i=0;i<60;++i){++s.sequence;hud.update(s,head,.016f);}
            CHECK(std::abs(hud.right.y)<.00001f);
            CHECK(ScaleHudPose::dot(ScaleHudPose::cross(hud.right,hud.up),head-hud.center)>0);
            for(float height:{.3f,1.4f,2.5f}){
                for(auto& h:s.hands){h.grip.position_y=height;h.grip.position_z=-.5f;}
                for(int i=0;i<90;++i){++s.sequence;hud.update(s,head,.016f);}
                const auto normal=ScaleHudPose::cross(hud.right,hud.up);
                CHECK(ScaleHudPose::dot(normal,ScaleHudPose::norm(head-hud.anchor))>.999f);
                CHECK(std::abs(ScaleHudPose::dot(hud.center-hud.anchor,normal)+.05f)<.00001f);
                CHECK(std::abs(ScaleHudPose::dot(hud.center-hud.anchor,hud.up)-.1f)<.00001f);
                CHECK(std::abs(hud.right.y)<.00001f);
            }
            std::swap(s.hands[0].grip.position_x,s.hands[1].grip.position_x);
            s.hands[0].grip.position_y=1.f;
            ++s.sequence;hud.update(s,head,.016f);
            CHECK(hud.right.x<-.99f&&std::abs(hud.anchor.y-1.75f)<.0001f);
            CHECK(hud.center.y<hud.anchor.y);
            const auto stable=hud;s.hands[0].grip.position_tracked=false;
            ++s.sequence;hud.update(s,head,.016f);CHECK(!hud.valid&&ui_length(hud.center-stable.center)<.0001f);
            // Co-located hands retain a finite, stable basis.
            s.hands[0].grip=s.hands[1].grip;++s.sequence;hud.update(s,head,.016f);
            CHECK(std::isfinite(hud.up.x)&&std::abs(ui_length(hud.right)-1)<.0001f);
        }
        {
            using namespace ts3vr;
            ScaleHudDisplay hud;
            auto tick=[&](uint64_t id,uint64_t ms,uint64_t intent,bool two,float scale){
                hud.advance(id,ms,intent,two,scale,1.f,60.f);
            };
            tick(1,100,0,false,1);
            CHECK(hud.alpha==0);
            tick(2,225,1,true,30.5f);
            CHECK(hud.alpha==.5f&&hud.fraction==.5f&&hud.warning==0);
            CHECK(hud.symbol_scale()==.625f&&std::abs(hud.handle_offset()-.12f)<.00001f);
            tick(2,235,1,true,30.5f);
            CHECK(hud.alpha==.5f);
            tick(3,2600,1,true,30.5f);
            CHECK(hud.alpha==1&&hud.warning==0);
            tick(4,2725,2,false,1);
            CHECK(hud.alpha==.5f&&hud.warning==1);
            tick(5,2850,2,false,1);
            CHECK(hud.alpha==0);
            tick(6,3100,3,false,60);
            CHECK(hud.alpha==1&&hud.fraction==1&&hud.warning==1);
            CHECK(hud.symbol_scale()==1&&std::abs(hud.handle_offset()-.044f)<.00001f);
            for(unsigned step=0;step<=100;++step){
                auto sample=hud;
                sample.fraction=step*.01f;
                const auto radii=sample.diamond_radii();
                CHECK(std::abs(radii.x-.4f*radii.y)<.000001f);
                CHECK(std::abs(radii.y*2-(.027f+.081f*sample.fraction))<.000001f);
            }
            tick(7,4099,3,false,30.5f);
            CHECK(hud.alpha==1&&hud.warning<.01f);
            tick(8,4350,3,false,30.5f);
            CHECK(hud.alpha==0);
        }
        {
            using namespace ts3vr;
            const auto quad=[](double z,unsigned id){UiBlendPolygon p;p.material=id;
                p.vertices={{-1,-1,z,0,0},{1,-1,z,1,0},{1,1,z,1,1},{-1,1,z,0,1}};return p;};
            // Submission order must not affect a near translucent window over
            // another translucent window, or two intersecting window planes.
            UiBlendTree tree;std::vector<unsigned> order;
            CHECK(tree.build({quad(-1,1),quad(-3,3),quad(-2,2)}));
            tree.draw([&](const UiBlendPolygon& p){order.push_back(p.material);});
            CHECK((order==std::vector<unsigned>{3,2,1}));
            auto slanted=quad(-2,4);slanted.vertices[0].z=slanted.vertices[3].z=-3;
            slanted.vertices[1].z=slanted.vertices[2].z=-1;
            CHECK(tree.build({quad(-2,2),slanted}));order.clear();
            double area=0;
            tree.draw([&](const UiBlendPolygon& p){order.push_back(p.material);
                if(p.material==4)for(const auto& v:p.vertices){CHECK(std::abs(v.u-(v.x+1)*.5)<1e-9);CHECK(std::abs(v.z-(v.x-2))<1e-9);}
                if(p.material==4)for(size_t i=0;i<p.vertices.size();++i){const auto& a=p.vertices[i];const auto& b=p.vertices[(i+1)%p.vertices.size()];area+=(a.x*b.y-b.x*a.y)*.5;}});
            CHECK((order==std::vector<unsigned>{4,2,4}));CHECK(std::abs(area-4)<1e-9);
            CHECK(tree.build({quad(-2,7),quad(-2,8)}));order.clear();
            tree.draw([&](const UiBlendPolygon& p){order.push_back(p.material);});CHECK((order==std::vector<unsigned>{7,8}));
            std::vector<UiBlendPolygon> long_chain;
            for(unsigned i=0;i<1200;++i)long_chain.push_back(quad(-.5-double(i)*.001,i));
            CHECK(tree.build(long_chain));order.clear();
            tree.draw([&](const UiBlendPolygon& p){order.push_back(p.material);});
            CHECK(order.size()==1200&&order.front()==1199&&order.back()==0);
            // Correct source-over alpha keeps a Stock glyph on opaque chrome
            // opaque; desktop-style alpha squaring incorrectly punches holes.
            for(float a:{0.f,.05f,.2f,.7f,1.f})CHECK(std::abs(a+1.f*(1.f-a)-1.f)<1e-6f);
        }
        {
            using namespace ts3vr;
            for(float k:{.01f,1.f,3.f,10.f}){
                const float arc=.023f, half=hand_panel_strip_width(arc,k)*.5f;
                const float angle=arc*k*.5f;
                // Adjacent tangent planes meet at x=0; the old arc/2 leaves a gap.
                CHECK(std::abs(std::sin(-angle)/k+std::cos(angle)*half)<.000001f);
            }
            for(float scale:{1.f,2.f,5.f,16.f,60.f}){
                CHECK(god_ray_reach(3,scale)==2.f);CHECK(god_current_ray_reach()==2.f);
                CHECK(std::abs(god_fraction_scale(god_scale_fraction(scale))-scale)<.0001f);
            }
            for(float distance:{.2f,2.f,20.f,200.f,800.f})CHECK(std::abs(world_info_marker_width(distance)/distance-.042f/1.3f)<.00001f);
            CHECK(!overview_at_scale(false,58) && overview_at_scale(false,60));
            CHECK(overview_at_scale(true,58) && !overview_at_scale(true,55));
            CHECK(selected_tag_opacity(8)==0 && selected_tag_opacity(15)==1);
            CHECK(selected_tag_opacity(12)==.5f);
            CHECK(god_surface_in_reach(25.65f,true,true));
            CHECK(!god_surface_in_reach(25.65f,false,true));
            CHECK(!god_surface_in_reach(25.65f,true,false));
            CHECK(god_surface_in_reach(2.f,false,false));
            CHECK(!god_surface_in_reach(0.f,true,true));
            CHECK(!god_surface_in_reach(std::numeric_limits<float>::infinity(),true,true));
            CHECK(god_marker_reach(2.f,25.65f,true)==25.65f);
            CHECK(god_marker_reach(2.f,25.65f,false)==2.f);
            CHECK(god_marker_reach(2.f,.76f,true)==.76f);
            CHECK(god_marker_reach(2.f,.76f,false)==.76f);
            CHECK(god_marker_reach(2.f,0.f,true)==2.f);
            CHECK(god_marker_reach(2.f,-1.f,true)==2.f);
            CHECK(god_tool_reach(false,1,1)==2.f);
            CHECK(god_tool_reach(true,1,1)==40.f);
            CHECK(god_tool_reach(true,1,10)==4.f);
            CHECK(god_tool_reach(true,1,60)==2.f);
            CHECK(god_tool_reach(true,0,1)==2.f);
            PieFirstReply reply;
            reply.start(1000,true);
            CHECK(reply.waiting(1215,true,false));
            CHECK(reply.waiting(1442,true,false));
            CHECK(!reply.waiting(1834,true,true));
            CHECK(!reply.waiting(1840,true,false));
            reply.start(2000,true);
            CHECK(reply.waiting(3499,true,false));
            CHECK(!reply.waiting(3500,true,false));
            reply.start(4000,false);
            CHECK(!reply.waiting(4001,true,false));
            reply.start(5000,true);
            CHECK(!reply.waiting(5001,false,false));
            CHECK(!reply.waiting(5002,true,false));
            // Sunset Valley. Stock and GPU agreed on the purchased couch
            // after returning to live mode, 2.42367 m from the controller.
            const bool previous_seat=god_seating_lesson.exchange(true);
            CHECK(god_tool_reach(furniture_ray_active(),1.f,4.00027f)>2.42367f);
            const float seat_reach=god_tool_reach(furniture_ray_active(),1.f,4.00026f);
            CHECK(pie_world_anchor_in_reach(2.22251f,seat_reach));
            CHECK(!pie_world_anchor_in_reach(2.22251f,god_current_ray_reach()));
            CHECK(!pie_world_anchor_in_reach(.01f,seat_reach));
            CHECK(!pie_world_anchor_in_reach(seat_reach+.1f,seat_reach));
            CHECK(god_current_ray_reach()==2.f);
            god_seating_lesson.store(previous_seat);
            CHECK(!furniture_ray_active());
            CHECK(god_tool_reach(furniture_ray_active(),1.f,4.00027f)==2.f);
            const float base=god_universal_ray_meters;
            CHECK(god_ray_alpha(0,base)==0&&god_ray_alpha(god_ray_fade_start(),base)==0);
            CHECK(std::abs(god_ray_alpha(god_ray_fade_start()+.05f,base)-.5f)<.00001f);
            CHECK(god_ray_alpha(god_ray_fade_end()+.000001f,base)==1&&god_ray_alpha(base,base)==1);
            // Shortening a world hit only clips the same metre-space curve.
            for(float length:{.03f,.08f,.15f,.25f,.5f,1.f,2.f})for(int i=0;i<=100;++i){
                const float distance=length*i/100;
                CHECK(std::abs(god_ray_alpha(distance,length)-god_ray_alpha(distance,base))<.00001f);
                if(distance<=god_ray_fade_start())CHECK(god_ray_alpha(distance,length,true)==0);
            }
            CHECK(god_ray_alpha(.70f*base,base,true)>.99999f&&god_ray_alpha(base,base,true)==0);
            CHECK(std::abs(god_ray_alpha(.85f*base,base,true)-.5f)<.00001f);
            CHECK(std::abs(god_ray_fade_end()+stock_hand_neutral_tip(1).y-.03f)<.00001f);
            CHECK(god_ray_alpha(.95f*base,base)==1); // 3D endpoint unchanged
            CHECK(std::abs(god_ray_radius(1)/god_ray_radius(60)-1.5f)<.00001f);
            CHECK(god_ray_radius(god_fraction_scale(.25f))==god_ray_radius(60));
            const UiVec viewer{0,1.7f,0};
            for(float distance:{0.f,.39f,.55f,.80f,1.145f,3.f}){
                const auto p=pie_reading_anchor(viewer+UiVec{0,0,-distance},viewer,{0,0,-1});
                CHECK(std::abs(ui_length(p-viewer)-std::clamp(distance-.045f,.57f,1.10f))<.0001f);
            }
            for(const auto point:{UiVec{-.025f,1.475f,-.327f}, UiVec{0,1.1f,-.62f},
                                  UiVec{0,.85f,-1.43f}, UiVec{2,1.8f,-5.f}}){
                const PieReadingTarget pick{point,7};
                UiVec center{};
                for(int i=-24;i<=24;++i){
                    const UiVec eye=viewer+UiVec{i*.01f,i*.002f,-std::abs(i)*.005f};
                    CHECK(pick.resolve(eye,7,center));
                    CHECK(ui_dot(ui_unit(center-eye),ui_unit(point-eye))>.999999f);
                    const auto depth=std::clamp(ui_length(point-eye)-.045f,.57f,1.10f);
                    CHECK(std::abs(ui_length(center-eye)-depth)<.00001f);
                }
                const auto keep=center;
                CHECK(!pick.resolve(viewer,8,center));
                CHECK(!pick.resolve(point,7,center));
                CHECK(ui_length(center-keep)==0);
                CHECK(pick.resolve(viewer,7,center));
                CHECK(ui_length(center-pie_reading_anchor(point,viewer,{0,0,-1}))<.00001f);
            }
            for(auto target:{UiVec{.05f,.52f,-.1f}, UiVec{-.35f,1.21f,-.46f},UiVec{0,0,-12},UiVec{0,1.68f,0}}){
                const auto spot=pie_reading_anchor(target,viewer,{0,0,-1});
                CHECK(ui_length(spot-viewer)>=.5699f && ui_length(spot-viewer)<=1.1001f);
                SpatialPieFacing f;f.physical_hand_angles=true;
                const auto q=f.begin(spot,viewer,0,viewer);
                CHECK(ui_dot(ui_rotate(q,{0,0,1}),ui_unit(viewer-spot))>.999f);
                CHECK(std::abs(ui_rotate(q,{0,1,0}).x)<.001f);
            }
            SpatialPieFacing facing;const UiVec anchor{.12f,1.52f,-.51f},head{0,1.7f,0};
            const UiVec hand=anchor+UiVec{0,0,.12f};
            const auto initial=facing.begin(anchor,head,0,hand);
            CHECK(std::hypot(facing.yaw,facing.pitch)<SpatialPieFacing::limit());
            CHECK(std::abs(facing.pitch)<5); // dominant gravity-upright base
            for(auto extreme:{UiVec{5,3,-5},UiVec{-5,-3,-5},UiVec{0,20,0}}){
                UiQuat q=initial;for(int i=0;i<120;++i){const float old_yaw=facing.yaw,old_pitch=facing.pitch;q=facing.update(anchor,extreme,hand,.016f);
                    CHECK(std::hypot(facing.yaw-old_yaw,facing.pitch-old_pitch)<.6f);}
                CHECK(std::hypot(facing.yaw-facing.opening_yaw,facing.pitch)<=SpatialPieFacing::limit()+.001f);
                CHECK(std::abs(ui_rotate(q,{1,0,0}).y)<.00001f);
                SpatialPieInputPlane plane{1,{anchor,q},960,540,1000,1000};
                const auto p=spatial_pie_pointer(plane,anchor+ui_rotate(q,{.1f,.05f,0}));
                CHECK(std::abs(p.x-1060)<.001f&&std::abs(p.y-490)<.001f);
            }
            // Hand-only response remains small; holding Trigger is not an input
            // to the shared orientation used by both rendering and selection.
            facing.begin(anchor,head,0,hand);for(int i=0;i<150;++i)facing.update(anchor,head,hand,.016f);
            const float still=facing.yaw;
            for(int i=0;i<150;++i)facing.update(anchor,head,hand+UiVec{.25f,0,0},.016f);
            CHECK(facing.yaw>still+.1f&&facing.yaw<still+1.f);
            // CAS travel reserves a single grip, leaves its release in
            // place, and re-arms only after a tracked physical release.
            {
                CasGrabNavigation grab;
                OpenXRControllerSnapshot sample{};
                sample.session_focused=sample.sample_complete=true;
                sample.reference_space_generation=3;
                auto& hand=sample.hands[1];
                hand.active=hand.grip_active=hand.grip.action_active=true;
                hand.grip.position_valid=hand.grip.position_tracked=true;
                hand.grip_pressed=true;
                grab.update(sample,{false,false},true);
                CHECK(grab.owner==-1);
                hand.grip_pressed=false;
                grab.update(sample,{false,false},true);
                hand.grip_pressed=true;
                grab.update(sample,{false,false},true);
                CHECK(grab.owner==1&&ui_length(grab.offset)==0);
                hand.grip.position_z=.30f;
                grab.update(sample,{false,false},true);
                CHECK(std::abs(grab.offset.z+.30f)<.001f);
                hand.grip.position_z=.60f;
                grab.update(sample,{false,false},true);
                hand.grip.position_z=.90f;
                grab.update(sample,{false,false},true);
                CHECK(std::abs(grab.offset.z+.90f)<.001f);
                grab.update(sample,{false,true},true);
                CHECK(grab.owner==-1);
                hand.grip.position_z=.75f;
                grab.update(sample,{false,false},true);
                CHECK(grab.owner==-1&&std::abs(grab.offset.z+.90f)<.001f);
                hand.grip_pressed=false;
                grab.update(sample,{false,false},true);
                hand.grip_pressed=true;
                grab.update(sample,{false,false},true);
                CHECK(grab.owner==1);
                sample.session_focused=false;
                grab.update(sample,{false,false},true);
                CHECK(grab.owner==-1&&std::abs(grab.offset.z+.90f)<.001f);
                sample.session_focused=true;
                ++sample.reference_space_generation;
                grab.update(sample,{false,false},true);
                CHECK(grab.owner==-1&&ui_length(grab.offset)==0);
                auto& left=sample.hands[0];
                left.active=left.grip_active=left.grip.action_active=true;
                left.grip.position_valid=left.grip.position_tracked=true;
                left.grip.position_x=-.20f;hand.grip.position_x=.20f;
                left.grip.position_z=hand.grip.position_z=0.f;
                left.grip_pressed=hand.grip_pressed=false;
                grab.update(sample,{false,false},true);
                left.grip_pressed=hand.grip_pressed=true;
                grab.update(sample,{false,false},true);
                CHECK(grab.owner==0&&grab.second==1&&ui_length(grab.offset)==0);
                left.grip.position_x=-.30f;hand.grip.position_x=.30f;
                grab.update(sample,{false,false},true);
                CHECK(std::abs(grab.offset.z+.20f)<.001f);
                const auto before=grab.offset;
                left.grip_pressed=false;
                grab.update(sample,{false,false},true);
                CHECK(grab.owner==1&&grab.second==-1&&ui_length(grab.offset-before)<.001f);
            }
            CHECK(god_translation_scale(1.f)==1.f); CHECK(god_translation_scale(16.f)==16.f); CHECK(god_translation_scale(60.f)==60.f);
            OpenXRControllerSnapshot s;s.session_focused=s.sample_complete=true;s.reference_space_generation=3;
            for(unsigned h=0;h<2;++h){auto& hand=s.hands[h];hand.grip.action_active=hand.grip.position_tracked=hand.grip.orientation_tracked=true;
                hand.grip.position_x=h?.2f:-.2f;hand.grip.position_z=-.5f;hand.grip.position_y=-.3f;hand.stick_active=true;}
            {
                EntryZoomTarget target;
                target.consider({0,-1,-5},{},{0,0,-1},true);
                target.consider({0,-10,5},{},{0,0,-1},true);
                CHECK(!target.valid);
                target.consider({0,-10,-20},{},{0,0,-1},false);
                CHECK(target.ready(0,0,149) && !target.ready(0,0,150));
                CHECK(!target.ready(1,0,0) && !target.ready(0,1,0));
                auto pair=s;
                GodNavigation entry;
                entry.scale=32.f;
                const auto update=[&](float span,bool held) {
                    for(int i=0;i<2;++i){
                        pair.hands[i].grip.position_x=(i ? .5f : -.5f)*span;
                        pair.hands[i].grip_pressed=held;
                    }
                    god_navigation_update(entry,pair,{false,false},{},0,1,.016f,&target.at);
                };
                update(.16f,false);
                for(int i=0;i<14;++i)update(.16f,true);
                CHECK(ui_length(entry.offset)<.001f);
                const UiVec pin=target.at;
                target.at.x=50.f; // Looking elsewhere cannot redirect an active gesture.
                update(.4f,true);
                CHECK(entry.offset.y<-100.f);
                CHECK(ui_length(entry.offset+pin*entry.scale-pin*32.f)<.01f);
                update(.16f,true);
                CHECK(ui_length(entry.offset)<.01f);
                update(.16f,false);
            }
            for (float initial : {0.f, .087f, .10f}) {
                auto pair=s;
                GodNavigation close;
                close.scale=32.f;
                const auto update=[&](float span,bool grip) {
                    for(int i=0;i<2;++i){
                        pair.hands[i].grip.position_x=(i ? .5f : -.5f)*span;
                        pair.hands[i].grip_pressed=grip;
                    }
                    god_navigation_update(close,pair,{false,false},{},0,1,.016f);
                };
                update(initial,false);
                for(int i=0;i<14;++i)update(initial,true);
                CHECK(close.second==1 && close.scale==32.f);
                update(.097f,true);
                CHECK(close.scale==32.f);
                update(.34f,true);
                CHECK(close.scale<31.f);
                update(.04f,true);
                CHECK(std::abs(close.scale-32.f)<.001f);
                update(.04f,false);
                CHECK(close.owner<0);
            }
            GodNavigation n;god_navigation_update(n,s,{false,false},{},0,1,.016f);
            s.hands[0].grip_pressed=true;god_navigation_update(n,s,{false,false},{},0,1,.016f);
            s.hands[1].grip_pressed=true;for(unsigned i=0;i<6;++i)god_navigation_update(n,s,{false,false},{},0,1,.016f);
            CHECK(n.owner==0&&n.second<0&&n.scale_intent==0);
            s.hands[0].grip_pressed=false;god_navigation_update(n,s,{false,false},{},0,1,.016f);
            CHECK(n.owner==1&&n.second<0&&n.scale==1&&n.scale_intent==0);
            s.hands[1].grip_pressed=false;god_navigation_update(n,s,{false,false},{},0,1,.016f);
            const UiVec pivot{0,-.3f,-.5f};
            const auto original=n.offset+pivot*n.scale;
            for(unsigned i=0;i<5;++i){s.hands[0].stick_y=1;god_navigation_update(n,s,{false,false},{},0,1,.016f);
                CHECK(ui_length(n.offset+pivot*n.scale-original)<.0001f);
                s.hands[0].stick_y=0;god_navigation_update(n,s,{false,false},{},0,1,.016f);}
            CHECK(n.scale==god_scale_near&&n.scale_intent==5); // End-stop attempts still notify HUD.
            for(unsigned i=0;i<5;++i){s.hands[0].stick_y=-1;god_navigation_update(n,s,{false,false},{},0,1,.016f);
                CHECK(ui_length(n.offset+pivot*n.scale-original)<.0001f);
                s.hands[0].stick_y=0;god_navigation_update(n,s,{false,false},{},0,1,.016f);}
            CHECK(n.scale==god_scale_far&&n.scale_intent==10);
            // Reproduce the menu-to-neutral hand change in Edit Town. The
            // previous 60 -> 1 trip left the eye 19.175 units underground.
            for(float units : {1.f, 3.f}) {
                auto input=s;
                GodNavigation zoom;
                auto tap=[&](float direction,float height,float x){
                    for(auto& h:input.hands) h.grip.position_y=height;
                    input.hands[0].grip.position_x=x-.2f;
                    input.hands[1].grip.position_x=x+.2f;
                    input.hands[0].stick_y=0;
                    god_navigation_update(zoom,input,{false,false},{},0,units,.016f);
                    input.hands[0].stick_y=direction;
                    god_navigation_update(zoom,input,{false,false},{},0,units,.016f);
                };
                for(int j=0;j<4;++j)tap(-1,-.11f,.075f);
                CHECK(zoom.scale==god_scale_far && std::abs(zoom.offset.y-6.49f*units)<.0001f);
                for(int j=0;j<4;++j)tap(1,-.435f,.02f);
                CHECK(zoom.scale==god_scale_near && std::abs(zoom.offset.y)<.0001f);
                CHECK(std::abs(zoom.offset.x+3.245f*units)<.0001f);
                // A new excursion takes a fresh height. An end-stop tap,
                // or one missing tracking sample, must not change it mid-trip.
                for(int j=0;j<4;++j)tap(-1,j?-.22f:-.4f,0);
                tap(-1,.1f,0);
                CHECK(std::abs(zoom.offset.y-23.6f*units)<.0001f);
                input.hands[1].grip.position_tracked=false;
                tap(1,-.1f,0);
                input.hands[1].grip.position_tracked=true;
                for(int j=0;j<3;++j)tap(1,.15f,0);
                CHECK(zoom.scale==god_scale_near && std::abs(zoom.offset.y)<.0001f);
            }
            // Marker frame depends on location only, and its front faces the player.
            for(UiVec marker: {UiVec{2,0,-3},UiVec{-2,4,-1},UiVec{0,-2,0}}){
                auto q=world_marker_facing(marker,{});auto front=ui_rotate(q,{0,0,1});auto to=UiVec{}-marker;
                CHECK((front.x*to.x+front.y*to.y+front.z*to.z)/ui_length(to)>.999f);
            }
            ControllerPoseFilter filter;for(auto& h:s.hands){h.aim=h.grip;h.trigger_pressed=true;}
            filter.update(s,.01f);const float original_x=s.hands[0].aim.position_x;s.hands[0].aim.position_x+=.002f;s.hands[0].grip.position_x+=.002f;
            filter.update(s,.01f);CHECK(s.hands[0].aim.position_x>original_x&&s.hands[0].aim.position_x<original_x+.002f);
            CHECK(s.hands[0].trigger_pressed);s.hands[0].aim.position_tracked=false;filter.update(s,.01f);CHECK(!s.hands[0].aim.position_tracked);
        }
        {
            using namespace ts3vr;
            ControllerPoseFilter filter;OpenXRControllerSnapshot raw{};
            raw.sample_complete=raw.session_focused=true;raw.reference_space_generation=1;
            auto& hand=raw.hands[1];hand.grip.position_tracked=hand.grip.orientation_tracked=true;
            hand.aim=hand.grip;hand.aim.position_z=-.04f;
            float noise=0,filtered_noise=0;
            for(int i=0;i<160;++i){hand.grip.position_x=(i%2?.001f:-.001f);hand.aim.position_x=hand.grip.position_x;
                auto sample=raw;filter.update(sample,.011f);
                CHECK(std::abs(sample.hands[1].aim.position_z-sample.hands[1].grip.position_z+.04f)<1e-6f);
                if(i>30){noise+=hand.grip.position_x*hand.grip.position_x;filtered_noise+=sample.hands[1].grip.position_x*sample.hands[1].grip.position_x;}}
            CHECK(filtered_noise<noise*.1f);
            hand.grip.position_x=hand.aim.position_x=.1f;auto moved=raw;filter.update(moved,.011f);
            CHECK(moved.hands[1].grip.position_x>.08f);
            raw.reference_space_generation=2;auto recentered=raw;filter.update(recentered,.011f);
            CHECK(recentered.hands[1].grip.position_x==.1f);
            float angular_noise=0,filtered_angular=0;
            for(int i=0;i<180;++i){const auto q=ui_euler(0,i%2?.3f:-.3f,0);
                hand.grip.orientation_y=hand.aim.orientation_y=q.y;hand.grip.orientation_w=hand.aim.orientation_w=q.w;
                auto sample=raw;filter.update(sample,.011f);
                CHECK(std::abs(sample.hands[1].aim.orientation_y-sample.hands[1].grip.orientation_y)<1e-6f);
                if(i>30){angular_noise+=q.y*q.y;filtered_angular+=sample.hands[1].aim.orientation_y*sample.hands[1].aim.orientation_y;}}
            CHECK(filtered_angular<angular_noise*.1f);
            const auto q=ui_euler(0,12,0);hand.grip.orientation_y=hand.aim.orientation_y=q.y;hand.grip.orientation_w=hand.aim.orientation_w=q.w;
            auto turned=raw;filter.update(turned,.011f);CHECK(turned.hands[1].aim.orientation_y>q.y*.8f);
        }
        {
            using namespace ts3vr;
            for(float scale:{1.f,2.78f,7.746f,21.558f,60.f})for(float speed:{.0002f,.08f}){
                OpenXRControllerSnapshot s;s.session_focused=s.sample_complete=true;s.reference_space_generation=1;
                for(auto& h:s.hands){h.grip.action_active=h.grip.position_tracked=h.grip.orientation_tracked=true;h.grip.position_z=-.5f;}
                s.hands[0].grip.position_x=-.2f;s.hands[1].grip.position_x=.2f;
                GodNavigation n;n.scale=scale;god_navigation_update(n,s,{false,false},{},0,3,.011f);
                s.hands[0].grip_pressed=true;god_navigation_update(n,s,{false,false},{},0,3,.011f);
                auto anchor=n.offset+god_rotate(n.yaw,ui_pose(s.hands[0].grip).p)*(3*n.scale);
                for(unsigned frame=0;frame<20;++frame){s.hands[0].grip.position_x+=speed;s.hands[0].grip.position_y+=speed*.5f;s.hands[0].grip.position_z-=speed;
                    god_navigation_update(n,s,{false,false},{},0,3,.011f);
                    CHECK(ui_length(n.offset+god_rotate(n.yaw,ui_pose(s.hands[0].grip).p)*(3*n.scale)-anchor)<.0001f);}
            }
            SpatialPieInputPlane plane{7,{{.1f,.3f,-.5f},ui_euler(24,38,0)},960,540,1000,1000};
            auto center=spatial_pie_pointer(plane,plane.pose.p);CHECK(center.x==960&&center.y==540);
        {
            auto stick=plane;
            auto hit=[&](float x,float y,float a,float b){
                const auto p=spatial_pie_pointer(stick,spatial_pie_stick(stick,x,y));
                CHECK(std::abs(p.x-a)<.001f&&std::abs(p.y-b)<.001f);
            };
            hit(.2f,.1f,960,540);
            hit(.32f,0,1060,540);hit(0,1,960,440);hit(-1,0,860,540);
            hit(0,-1,960,640);
            stick.visible_regions_only=true;
            hit(1,0,960,540);
            stick.region_count=2;
            stick.regions[0]={948,532,972,548};
            stick.regions[1]={1000,460,1040,480};
            hit(.6f,.7f,1020,470);hit(-.6f,-.7f,960,540);
            stick.stock_x=stick.stock_y=2;
            stick.regions[0]={2060,1050,2100,1110};
            hit(1,0,1040,540);
        }
            for(UiVec offset:{UiVec{0,.12f,0},UiVec{-.20f,-.09f,0},UiVec{.2f,.1f,.05f}}){
                auto p=spatial_pie_pointer(plane,plane.pose.p+ui_rotate(plane.pose.q,offset));
                CHECK(std::abs(p.x-(960+offset.x*1000))<.001f&&std::abs(p.y-(540-offset.y*1000))<.001f);
            }
            CHECK(god_physical_scale_fraction(0,.3f)<god_physical_scale_fraction(.4f,.3f)-.4f);
        }
        {
            lesson_diagram_tests::check_diagrams();
            for(float pixels:{330.f,512.f,727.f,768.f}){
                const float h=ts3vr::lesson_card_width*pixels/512.f;
                const auto bottom=ts3vr::lesson_eye_height-h*.5f;
                const auto top=ts3vr::lesson_browser_offset(bottom,ts3vr::lesson_eye_depth)+.191f*.60f+.282f*.60f*132.f/336.f+.055f;
                CHECK(top/.82f < bottom/ts3vr::lesson_eye_depth);
                constexpr float u=ts3vr::lesson_card_width/512.f;
                const ts3vr::UiPanel::CornerAction action{(512-ts3vr::lesson_next_x)*u,ts3vr::lesson_next_bottom*u,ts3vr::lesson_next_hit*u*.5f};
                for(float scale:{.6f,1.f,1.8f}){
                    const float right=ts3vr::lesson_card_width*.5f,low=-h*.5f;
                    for(float dx:{-38.f,0.f,38.f})for(float dy:{-38.f,0.f,38.f}){
                        CHECK(action.contains((right-action.from_right+dx*u)*scale,(low+action.from_bottom+dy*u)*scale,right,low,scale));
                    }
                    CHECK(!action.contains(right*scale,0,right,low,scale));
                    CHECK(!action.contains(0,low*scale,right,low,scale));
                }
            }
            for(float dx:{-18.f,18.f})for(float dy:{-13.f,13.f}){
                const auto offset=ts3vr::lesson_arrow_offset(dx,dy,32,28,.041f,.029f);
                CHECK(offset.size>0 && offset.x*dx>0 && offset.y*dy<0);
                CHECK(offset.x*dx>0 && std::abs(offset.x)<=.5f*(.041f+offset.size));
                CHECK(std::abs(offset.y)>.30f*offset.size);
                CHECK(std::abs(offset.y)-.44f*offset.size<.0145f);
                CHECK(std::abs(offset.y)<=.5f*(.029f+offset.size));
            }
            CHECK(!ts3vr::lesson_arrow_offset(4,4,0,0,.03f,.03f).size);
            CHECK(!ts3vr::lesson_arrow_offset(4,4,1024,768,.03f,.03f).size);
            const auto portrait=ts3vr::lesson_arrow_offset(39,-41,70,70,.02417f,.02417f);
            CHECK(portrait.x>.30f*portrait.size&&portrait.y>.30f*portrait.size);
            // At either diagonal and throughout the bounce, the projected
            // Stock corner must land on the action, never on a sibling.
            for(const auto dims:{std::array<float,2>{.04963f,.02861f}, // couch
                                 std::array<float,2>{.01209f,.05398f}, // mood
                                 std::array<float,2>{.02418f,.01474f}, // floor
                                 std::array<float,2>{.02417f,.02417f}}){
                for(float scale:{.55f,1.f,1.8f})for(float sign:{-1.f,1.f})
                for(float side:{-1.f,1.f})for(float frame:{30.f,39.f,46.f,55.f,70.f}){
                    const float w=scale*dims[0],h=scale*dims[1];
                    const auto p=ts3vr::lesson_arrow_offset(frame*sign,frame*side,70,70,w,h);
                    CHECK(p.x*sign>0 && p.y*side<0);
                    CHECK(std::abs(std::abs(p.x)-std::abs(p.y))<1e-6f);
                    for(float corner:{.10f,.14f,.38f,.46f,.50f}){
                        CHECK(std::abs(std::abs(p.x)-corner*p.size)<.5f*w);
                        CHECK(std::abs(std::abs(p.y)-corner*p.size)<.5f*h);
                    }
                }
            }
            CHECK(ts3vr::lesson_arrow_offset(44,-46,70,70,.02417f,.02417f).y>portrait.y);
            CHECK(ts3vr::lesson_arrow_offset(0,39,70,70,.02417f,.02417f).x==0);
            struct Crop {float left,top,right,bottom;};
            CHECK(ts3vr::lesson_display_text(L"500 \u00a7 erhalten")==L"500\u00a0\u00a7 erhalten");
            CHECK(ts3vr::lesson_display_text(L"\u00a7 500")==L"\u00a7\u00a0500");
            CHECK(ts3vr::lesson_display_text(L"500\n\u00a7")==L"500\n\u00a7");
            CHECK(ts3vr::lesson_display_text(L"").empty());
            CHECK(ts3vr::contextual_lesson(0,L"Story",L"Old")==L"Story");
            CHECK(ts3vr::contextual_lesson(0,L"A-B - C",L"")==L"A-B - C");
            CHECK(ts3vr::lesson_prose(0xac38fd68u,L"A-B - sie")==L"A-B. Sie");
            CHECK(ts3vr::lesson_prose(0x1fe58045u,L"A \u2013 your")==L"A! Your");
            CHECK(ts3vr::lesson_prose(0x25110706u,L"A \u2014 Tw\u00f3j")==L"A! Tw\u00f3j");
            CHECK(ts3vr::lesson_prose(0x1c1169b6u,L"Versprichst deinem")==L"Versprichst du deinem");
            CHECK(ts3vr::contextual_lesson(3,L"Changed",L"VR")==L"VR");
            CHECK(ts3vr::contextual_lesson(3,L"Changed",L"")==L"Changed");
            CHECK(ts3vr::lesson_display_text(ts3vr::lesson_device_text(L"[[Stick|Pad]]~Tip",0))==L"Stick\n\nTip");
            CHECK(ts3vr::lesson_device_text(L"A [[Stick|Pad]] B",3)==L"A Pad B");
            CHECK(ts3vr::lesson_device_text(L"A [[Stick|Pad]] B",4)==L"A Stick B");
            CHECK(ts3vr::lesson_variant_text(L"[[Left|Right]] palm",false)==L"Left palm");
            CHECK(ts3vr::lesson_variant_text(L"[[Left|Right]] palm",true)==L"Right palm");
            const auto welcome=ts3vr::entry_greeting_bounds(Crop{4,525,336,842});
            CHECK(welcome.top==623 && welcome.bottom==904 && welcome.left==4 && welcome.right==336);
            const auto original=ts3vr::entry_greeting_bounds(Crop{4,522,336,842});
            CHECK(original.top==522 && original.bottom==842);
            const auto limit=ts3vr::lesson_arrow_offset(800,600,32,32,.02f,.02f);
            CHECK(limit.x<.025f&&limit.y>-.025f);
            ts3vr::StockScrollHold hold;
            for(int i=2;i<=5;++i){
                float x=i==2?-1.f:i==3?1.f:0.f,y=i==4?1.f:i==5?-1.f:0.f;
                CHECK(hold.tick(i,x,y,true,100)==i);
                CHECK(hold.acquire(i,1,44,0,10,110,220,100));
                CHECK(!hold.tick(0,x,y,true,444));
                for(unsigned now=445;now<60000;now+=93){
                    CHECK(hold.tick(0,x,y,true,now)==i);
                    CHECK(hold.acquire(i,1,44,0,10,110,220,now));
                    CHECK(!hold.tick(0,x,y,true,now+92));
                }
                CHECK(!hold.acquire(i,1,45,0,10,110,220,61000));
                CHECK(!hold.tick(0,x,y,true,63000));
                CHECK(hold.acquire(i,1,44,0,10,110,220,100));
                CHECK(!hold.acquire(i,0,44,0,10,110,220,500));
                CHECK(hold.acquire(i,1,44,0,10,110,220,100));
                CHECK(!hold.acquire(i,1,44,10,10,110,220,500));
                CHECK(hold.acquire(i,1,44,0,10,110,220,100));
                CHECK(!hold.tick(0,x,y,false,500)&&!hold.tick(0,x,y,true,501));
                CHECK(hold.acquire(i,1,44,0,10,110,220,100));
                CHECK(!hold.tick(0,0,0,true,500)&&!hold.tick(0,x,y,true,800));
            }
        }
        {
            ts3vr::GodNavigation a,b;
            ts3vr::LessonGesture gesture;
            a.owner=b.owner=0;a.generation=b.generation=3;
            b.offset.x=.04f;
            CHECK(gesture.sample(1,a,b)==1);
            CHECK(gesture.sample(3,a,b)==0);
            b.offset.y=-.05f;
            CHECK(!gesture.sample(4,a,b));
            b.yaw=3.f;b.scale=1.1f;
            CHECK(!gesture.sample(2,a,b)&&!gesture.sample(5,a,b));
            a.second=b.second=1;
            CHECK(!gesture.sample(1,a,b));
            CHECK(gesture.sample(4,a,b)==4);
            b.yaw=0;
            CHECK(!gesture.sample(4,a,b)); // Zoom and lift alone do not turn.
            b.yaw=-3.f;
            CHECK(gesture.sample(4,a,b)==-4);
            CHECK(gesture.sample(4,a,a)==0);
            b.yaw=3.f;
            CHECK(gesture.sample(2,a,b)==2);
            CHECK(gesture.sample(5,a,b)==5);
            b.generation++;
            CHECK(!gesture.sample(4,a,b));
            CHECK(!gesture.sample(2,a,b)&&!gesture.sample(5,a,b));
            b=a;b.scale=.95f;
            CHECK(gesture.sample(5,a,b)==-5);
            CHECK(!gesture.sample(0,a,b));
        }
        {
            ts3vr::RightStickUiState s;
            CHECK(!s.deflection(-1,0,true,0)); // held at startup
            CHECK(!s.deflection(0,0,true,1));
            CHECK(s.deflection(-1,0,true,2)==2);
            s.mode=ts3vr::RightStickMode::Options;
            CHECK(!s.observe_stock_options(false)); // queued open is not a closed dialog
            CHECK(!s.observe_stock_options(false)); // Stock may open after several frames
            CHECK(!s.observe_stock_options(true));
            CHECK(s.observe_stock_options(false)); // only disappearance after real presence
            CHECK(!s.deflection(0,0,true,3));
            CHECK(s.deflection(0,-1,true,4)==5);
            CHECK(s.close_current(4)); // closes only, never opens World Info
            CHECK(s.mode==ts3vr::RightStickMode::None);
            s.awaiting_stock_close=true;
            CHECK(!s.deflection(0,0,true,250));
            CHECK(!s.deflection(0,-1,true,260)); // no new mode until true Stock disposal
            s.stock_close_complete();
            CHECK(!s.deflection(0,-1,true,300));
            CHECK(!s.deflection(0,0,true,301));
            CHECK(s.deflection(0,-1,true,302)==5);
            s.mode=ts3vr::RightStickMode::WorldInfo;
            CHECK(!s.deflection(0,-1,true,302)); // held stick cannot toggle again
            CHECK(!s.deflection(0,0,true,303));
            CHECK(s.mode==ts3vr::RightStickMode::WorldInfo); // release keeps mode latched
            s.deflection(0,0,true,303);CHECK(s.deflection(0,-1,true,304)==5);
            CHECK(s.close_current(304));CHECK(!s.deflection(0,-1,true,600));
            s.deflection(0,0,true,601);CHECK(s.deflection(1,0,true,602)==3);
            CHECK(s.mode==ts3vr::RightStickMode::None); // unassigned is inert
            s.deflection(0,0,true,603);s.deflection(-1,0,false,604);
            CHECK(!s.deflection(-1,0,true,605)); // no focus/F8 held-signal action
        }
        {
            ts3vr::GodPickPressGate gate;
            CHECK(!gate.update(false,true,false,0));
            CHECK(!gate.update(true,true,false,10));
            CHECK(gate.update(true,true,true,90)); // real asynchronous result
            CHECK(gate.update(true,true,false,500)); // same held press
            CHECK(!gate.update(true,false,true,510)); // UI/context reserves
            CHECK(!gate.update(true,true,true,520)); // no held-signal restart
            CHECK(!gate.update(false,true,false,530));
            CHECK(!gate.update(true,true,false,540));
            CHECK(!gate.update(true,true,true,900)); // expired; require release
        }
        {
            using namespace ts3vr;GodNavigation nav;nav.owner=1;nav.generation=4;
            OpenXRControllerSnapshot sample;sample.reference_space_generation=4;
            sample.action_system_available=sample.sync_succeeded=sample.sample_complete=sample.session_focused=true;
            auto& hand=sample.hands[1];hand.active=hand.grip_active=hand.grip.action_active=true;
            hand.grip.position_valid=hand.grip.orientation_valid=hand.grip.position_tracked=hand.grip.orientation_tracked=true;
            hand.trigger_active=hand.trigger_pressed=true;
            CHECK(god_navigation_release_observed(nav,sample)); // Real Grip release + new trigger.
            GodPickPressGate fresh_press;CHECK(!fresh_press.update(false,false,false,0));
            CHECK(!fresh_press.update(true,god_navigation_release_observed(nav,sample),false,10));
            CHECK(fresh_press.update(true,true,true,40)); // Same existing native-pick deadline.
            GodPickPressGate held;CHECK(!held.update(true,false,false,0));
            CHECK(!held.update(true,god_navigation_release_observed(nav,sample),true,10)); // Held trigger never restarts.
            hand.grip_pressed=true;CHECK(!god_navigation_release_observed(nav,sample));hand.grip_pressed=false;
            sample.hands[0].grip_pressed=true;CHECK(!god_navigation_release_observed(nav,sample));sample.hands[0].grip_pressed=false;
            hand.grip.position_tracked=false;CHECK(!god_navigation_release_observed(nav,sample));hand.grip.position_tracked=true;
            hand.grip.orientation_valid=false;CHECK(!god_navigation_release_observed(nav,sample));hand.grip.orientation_valid=true;
            sample.reference_space_generation=5;CHECK(!god_navigation_release_observed(nav,sample));sample.reference_space_generation=4;
            sample.session_focused=false;CHECK(!god_navigation_release_observed(nav,sample));sample.session_focused=true;
            sample.sync_succeeded=false;CHECK(!god_navigation_release_observed(nav,sample));sample.sync_succeeded=true;
            nav.second=0;CHECK(!god_navigation_release_observed(nav,sample)); // Untracked former second hand.
            nav.second=-1;CHECK(god_navigation_release_observed(nav,sample));
            nav.owner=-1;CHECK(!god_navigation_release_observed(nav,sample)); // Inconsistent reservation fails closed.
        }
        {
            using namespace ts3vr;
            GodPickResult gpu; gpu.valid=true;gpu.generation=3;gpu.world={1127.34f,47.777f,1021.97f};
            GodStockPickObservation stock{gpu.world,100,3,0,6,true};
            CHECK(god_stock_pick_matches(gpu,stock,120)); // Terrain ID zero is legitimate.
            stock.world.x+=1;CHECK(!god_stock_pick_matches(gpu,stock,120)); // Other ray/cache.
            stock.world=gpu.world;stock.generation=2;CHECK(!god_stock_pick_matches(gpu,stock,120));
            stock.generation=3;CHECK(!god_stock_pick_matches(gpu,stock,280)); // Stale consumer.
            stock.type=0;CHECK(!god_stock_pick_matches(gpu,stock,120));
            stock.type=3;stock.valid=false;CHECK(!god_stock_pick_matches(gpu,stock,120));
            stock.valid=true;stock.world.y=std::numeric_limits<float>::quiet_NaN();
            CHECK(!god_stock_pick_matches(gpu,stock,120));
        }
        {
            using namespace ts3vr;
            GodPickResult hit;hit.valid=true;hit.hand=1;hit.generation=4;hit.tick=100;
            hit.aim.orientation_w=1;hit.local={0,0,-.10f};
            CHECK(god_tool_drag_pixels(.009f)>6.f);
            CHECK(god_tool_drag_pixels(.08f)<god_tool_drag_pixels(.18f));
            CHECK(god_tool_drag_pixels(.18f)<god_tool_drag_pixels(.60f));
            CHECK(god_tool_drag_pixels(.60f)==-god_tool_drag_pixels(-.60f));
            CHECK(god_tool_drag_pixels(1.7f)<=108.f);
            CHECK(god_tool_drag_pixels(NAN)==0.f);
            GodStockPickObservation obj{{},100,4,42,2,true};
            const UiPose straight{{0,0,0},{0,0,0,1}};
            CHECK(god_object_in_front_of_catalog(hit,obj,straight,1,4,115,.45f));
            CHECK(!god_object_in_front_of_catalog(hit,obj,straight,1,4,115,.12f));
            CHECK(!god_object_in_front_of_catalog(hit,obj,straight,0,4,115,.45f));
            CHECK(!god_object_in_front_of_catalog(hit,obj,straight,1,4,280,.45f));
            CHECK(!god_object_in_front_of_catalog(hit,obj,straight,1,5,115,.45f));
            obj.type=1;CHECK(!god_object_in_front_of_catalog(hit,obj,straight,1,4,115,.45f));
            obj.type=9;obj.id=0;CHECK(!god_object_in_front_of_catalog(hit,obj,straight,1,4,115,.45f));
            obj.id=42;hit.local={0,0,-.65f};
            CHECK(!god_object_in_front_of_catalog(hit,obj,straight,1,4,115,.85f));
            UiPose aim{{0,0,0},{0,0,0,1}};
            CHECK(std::abs(god_pick_contact_reach(hit,aim,1,4,120,2)-.65f)<.0001f);
            CHECK(god_pick_contact_reach(hit,aim,0,4,120,2)==2);
            CHECK(god_pick_contact_reach(hit,aim,1,5,120,2)==2);
            CHECK(god_pick_contact_reach(hit,aim,1,4,280,2)==2);
            aim.p.x=.04f;CHECK(god_pick_contact_reach(hit,aim,1,4,120,2)==2);
            aim.p.x=0;aim.q={0,std::sin(.05f),0,std::cos(.05f)};
            CHECK(god_pick_contact_reach(hit,aim,1,4,120,2)==2);
        }
        if(argc==2){
            // Read a real test environment-written arrangement in a fresh process,
            // relative to a different head origin. Never write the input file.
            using namespace ts3vr;
            SetEnvironmentVariableA("TS3VR_HAND_UI_CALIBRATION_FILE",argv[1]);
            std::ifstream in(std::string(argv[1])+".panels");std::string header;unsigned version=0,id=0;bool detached=false;UiPose saved;float scale=0,curve=0;
            CHECK(bool(in>>header>>version)&&header=="TS3VR-PERSONAL-PANELS"&&version==1);
            CHECK(bool(in>>id>>detached>>saved.p.x>>saved.p.y>>saved.p.z>>saved.q.x>>saved.q.y>>saved.q.z>>saved.q.w>>scale>>curve));
            CHECK(id<hand_panel_count&&detached&&(id>=4||hand_panel_personal_role(id)));
            hand_panel_set_head({1,2,3});UiPanel initial;initial.valid=true;
            std::array<UiPanel,4> workspaces{};
            const auto publish=[&]{if(id>=4)hand_panel_publish_personal(id,initial);else{workspaces[id]=initial;hand_panel_publish(workspaces,{},false);}};
            publish();
            const auto restored=hand_panels()[id];CHECK(ui_length(restored.pose.p-saved.p-UiVec{1,2,3})<.00001f);
            CHECK(std::abs(restored.scale-scale)<.00001f&&std::abs(restored.curvature-curve)<.00001f);
            CHECK(std::abs(ui_mul(ui_inverse(saved.q),restored.pose.q).w)> .99999f);
            initial.valid=false;publish();initial.valid=true;publish();
            CHECK(ui_length(hand_panels()[id].pose.p-restored.pose.p)<.00001f);
            std::cout<<"native panel arrangement reload/hide/show passed\n";return 0;
        }
        {
            using namespace ts3vr;GodNavigation n;n.scale=4;OpenXRControllerSnapshot s;s.session_focused=s.sample_complete=true;s.reference_space_generation=1;
            for(auto& h:s.hands){h.grip.action_active=h.grip.position_tracked=h.grip.orientation_tracked=true;}
            god_navigation_update(n,s,{false,false},{},0,1,.016f);s.hands[0].stick_active=true;s.hands[0].stick_y=1;
            CHECK(god_navigation_update(n,s,{false,false},{0,0,0},0,1,.05f));CHECK(n.scale<4&&ui_length(n.offset)==0);const float step=n.scale;god_navigation_update(n,s,{false,false},{},0,1,.05f);CHECK(n.scale==step);
            const auto position=n.offset;god_navigation_update(n,s,{true,false},{},0,1,.05f);CHECK(ui_length(n.offset-position)==0);
            s.hands[0].stick_y=0;s.hands[0].grip.position_x=-.2f;s.hands[1].grip.position_x=.2f;
            god_navigation_update(n,s,{false,false},{},0,1,.05f);s.hands[0].grip_pressed=s.hands[1].grip_pressed=true;
            god_navigation_update(n,s,{false,false},{},0,1,.05f);CHECK(n.owner==0&&n.second<0&&n.pending==1);
            for(unsigned i=0;i<12;++i)god_navigation_update(n,s,{false,false},{},0,1,.016f);
            CHECK(n.second==1); // A deliberate held pair is enough; no rotate/scale threshold.
            s.hands[0].grip.position_x=-.4f;s.hands[1].grip.position_x=.4f;
            for(unsigned i=0;i<100;++i)god_navigation_update(n,s,{false,false},{},0,1,.016f);CHECK(n.second==1);CHECK(std::abs(n.scale-god_fraction_scale(god_physical_scale_fraction(god_scale_fraction(n.start_scale),-.4f)))<.001f);CHECK(std::abs(n.offset.z-n.start_offset.z)<.001f);
            // The held world point remains fixed through combined XYZ motion,
            // yaw and scale, including during the smoothing transition.
            const auto held=n.start_offset+god_rotate(n.start_yaw,n.start_point)*n.start_scale;
            s.hands[0].grip.position_y=s.hands[1].grip.position_y=.3f;
            s.hands[0].grip.position_z=s.hands[1].grip.position_z=-.4f;
            for(unsigned i=0;i<100;++i){god_navigation_update(n,s,{false,false},{},0,1,.016f);
                const auto mapped=n.offset+god_rotate(n.yaw,n.filtered_point)*n.scale;CHECK(ui_length(mapped-held)<.00001f);}
            CHECK(n.offset.y<-.05f&&n.offset.z>n.start_offset.z+.05f);
            // Two full turns, including atan2's branch cut, retain continuous
            // yaw and the same actual midpoint anchor on every sample.
            const float yaw_begin=n.yaw;
            for(unsigned i=0;i<=720;++i){const float a=float(i)*.01745329252f;
                s.hands[0].grip.position_x=-.4f*std::cos(a);s.hands[1].grip.position_x=.4f*std::cos(a);
                s.hands[0].grip.position_z=-.4f-.4f*std::sin(a);s.hands[1].grip.position_z=-.4f+.4f*std::sin(a);
                const float previous=n.yaw;god_navigation_update(n,s,{false,false},{},0,1,.016f);
                CHECK(std::abs(n.yaw-previous)<1.01f);
                CHECK(ui_length(n.offset+god_rotate(n.yaw,n.filtered_point)*n.scale-held)<.00002f);
            }
            CHECK(std::abs(n.yaw-yaw_begin-720)<.02f);
            const float before_stacked=n.yaw;
            s.hands[0].grip.position_x=s.hands[1].grip.position_x=0;
            s.hands[0].grip.position_z=s.hands[1].grip.position_z=-.4f;
            s.hands[1].grip.position_y=.7f;
            god_navigation_update(n,s,{false,false},{},0,1,.016f);CHECK(n.yaw==before_stacked);
            s.hands[0].grip.position_x=.2f;s.hands[1].grip.position_x=-.2f;
            god_navigation_update(n,s,{false,false},{},0,1,.016f);CHECK(n.yaw==before_stacked);
            s.session_focused=false;god_navigation_update(n,s,{false,false},{},0,1,.016f);CHECK(n.owner<0);
            s.session_focused=true;god_navigation_update(n,s,{false,false},{},0,1,.016f);CHECK(n.owner<0); // held grip cannot rearm on focus recovery
            GodNavigation one;OpenXRControllerSnapshot solo=s;solo.hands[0].grip_pressed=solo.hands[1].grip_pressed=false;
            god_navigation_update(one,solo,{false,false},{},0,1,.016f);solo.hands[0].grip_pressed=true;god_navigation_update(one,solo,{false,false},{},0,1,.016f);
            solo.hands[0].grip.position_x+=.12f;solo.hands[0].grip.position_y+=.20f;solo.hands[0].grip.position_z-=.10f;
            for(unsigned i=0;i<100;++i)god_navigation_update(one,solo,{false,false},{},0,1,.016f);
            CHECK(one.offset.x<-.119f&&one.offset.y<-.199f&&one.offset.z>.099f); // one physical Grip, all three axes
            auto rotation=ui_euler(0,30,0);solo.hands[0].grip.orientation_y=rotation.y;solo.hands[0].grip.orientation_w=rotation.w;
            for(unsigned i=0;i<100;++i)god_navigation_update(one,solo,{false,false},{},0,1,.016f);CHECK(one.yaw==0);
            const auto vertical=ui_euler(89.9f,0,0);CHECK(std::abs(god_grip_twist(vertical,ui_mul(ui_euler(0,2,0),vertical))-2)<.01f);
            for(float scale:{god_scale_near,god_scale_far}){
                GodNavigation edge;edge.scale=scale;auto hands=solo;hands.hands[0].grip_pressed=hands.hands[1].grip_pressed=false;
                god_navigation_update(edge,hands,{false,false},{},0,1,.016f);hands.hands[0].grip_pressed=true;god_navigation_update(edge,hands,{false,false},{},0,1,.016f);
                hands.hands[0].grip.position_y+=.2f;for(unsigned i=0;i<80;++i)god_navigation_update(edge,hands,{false,false},{},0,1,.016f);
                CHECK(std::abs(edge.offset.y/god_translation_scale(scale)+.2f)<.00015f);CHECK(edge.scale==scale);
                const auto at=edge.offset;hands.hands[1].grip_pressed=true;god_navigation_update(edge,hands,{false,false},{},0,1,.016f);
                hands.hands[0].grip_pressed=false;god_navigation_update(edge,hands,{false,false},{},0,1,.016f);CHECK(edge.owner==1&&ui_length(edge.offset-at)<.001f);
            }
            {GodNavigation snap;auto hands=solo;for(auto& h:hands.hands){h.grip_pressed=false;h.stick_active=true;h.stick_x=h.stick_y=0;}
                god_navigation_update(snap,hands,{false,false},{},0,1,.016f);hands.hands[1].stick_x=1;god_navigation_update(snap,hands,{false,false},{},0,1,.016f);CHECK(snap.yaw==0);
                hands.hands[0].stick_x=1;for(unsigned i=0;i<90;++i)god_navigation_update(snap,hands,{false,false},{},0,1,.016f);CHECK(snap.yaw==-45&&ui_length(snap.offset)==0);
                god_smooth_turn=true;
                for (int frames:{30,90}) {
                    GodNavigation continuous;
                    const UiVec head{.48f,1.66f,-.37f};
                    hands.hands[0].stick_x=0;
                    god_navigation_update(continuous,hands,{false,false},head,0,1,1.f/frames);
                    hands.hands[0].stick_x=1;
                    for (int i=0;i<frames;++i) god_navigation_update(continuous,hands,{false,false},head,0,1,1.f/frames);
                    CHECK(std::abs(continuous.yaw+90)<.001f);
                    CHECK(ui_length(continuous.offset+god_rotate(continuous.yaw,head)-head)<.001f);
                    god_navigation_update(continuous,hands,{true,false},head,0,1,.03f);
                    god_navigation_update(continuous,hands,{false,false},head,0,1,.03f);
                    CHECK(std::abs(continuous.yaw+90)<.001f);
                    hands.hands[0].stick_x=0;
                    god_navigation_update(continuous,hands,{false,true},head,0,1,.03f);
                    hands.hands[0].stick_x=1;
                    god_navigation_update(continuous,hands,{false,false},head,0,1,.03f);
                    CHECK(std::abs(continuous.yaw+90)<.001f);
                }
                god_smooth_turn=false;
            }
            UiPanel curved;curved.curvature=1.2f;curved.left=-.5f;curved.right=.5f;for(float x:{-.45f,0.f,.45f}){const auto a=hand_panel_bend(curved,{x,.1f,0});const auto b=hand_panel_unbend(curved,a);CHECK(std::abs(b.x-x)<.0001f&&std::abs(b.z)<.0001f);}
            // A real two-hand hold carries the full contact constellation,
            // including pitch/roll and the wrist twist around the held chord.
            UiPanel free;free.left=-.5f;free.right=.5f;free.pose.p={.2f,1.3f,-.8f};
            const UiVec left=free.pose.p+UiVec{-.4f,0,0},right=free.pose.p+UiVec{.4f,0,0};
            const auto two=hand_panel_two_begin(free,left,right,{},{});
            const auto grab_rotation=ui_euler(18,28,22);const UiVec shift{.13f,-.09f,.17f};
            const auto left_next=free.pose.p+shift+ui_rotate(grab_rotation,(left-free.pose.p)*1.25f);
            const auto right_next=free.pose.p+shift+ui_rotate(grab_rotation,(right-free.pose.p)*1.25f);
            hand_panel_two_follow(free,two,left_next,right_next,grab_rotation,grab_rotation,1,1);
            CHECK(std::abs(free.scale-1.25f)<.0001f);
            CHECK(ui_length(free.pose.p-(two.start.pose.p+shift))<.0001f);
            CHECK(ui_length(ui_rotate(free.pose.q,{0,1,0})-ui_rotate(grab_rotation,{0,1,0}))<.0001f);
            for(unsigned h=0;h<2;++h){const auto actual=free.pose.p+ui_rotate(free.pose.q,hand_panel_bend(free,two.contact[h]*free.scale));
                CHECK(ui_length(actual-(h?right_next:left_next))<.0001f);}
            OpenXRControllerHandState hand;hand.grip_value=1;const auto curled=stock_hand_curl_target(hand);hand.grip_value=0;const auto rest=stock_hand_curl_target(hand);
            CHECK(curled[0]==rest[0]&&curled[2]>1&&rest[2]>0);CHECK(rest[2]<rest[3]&&rest[3]<rest[4]);CHECK(curled[1]==rest[1]);hand.thumb_touched=true;CHECK(stock_hand_curl_target(hand)[0]>rest[0]);
        }
        {
            using namespace ts3vr;
            // A mode hide/show must keep a player's transform and curvature.
            UiPanel panel;panel.valid=true;panel.pose.p={.3f,1.4f,-.7f};panel.dock=panel.pose;panel.scale=1.4f;panel.curvature=.7f;
            hand_panel_publish_personal(6,panel);auto hidden=panel;hidden.valid=false;hand_panel_publish_personal(6,hidden);
            auto different=panel;different.pose.p={-1,0,-1};different.scale=.5f;different.curvature=0;hand_panel_publish_personal(6,different);
            CHECK(hand_panels()[6].scale==1.4f&&hand_panels()[6].curvature==.7f);CHECK(hand_panels()[6].pose.p.x==.3f);
            // Physical cylinder/ray agrees with its unwrapped UI coordinate.
            panel.pose={};panel.scale=1;panel.left=-.5f;panel.right=.5f;panel.top=.3f;panel.bottom=-.3f;panel.curvature=1.2f;
            const auto target=hand_panel_bend(panel,{.4f,.1f,0});UiPose ray;ray.p=target+UiVec{0,0,.4f};float x=0,y=0,d=0;
            CHECK(hand_panel_ray(panel,ray,x,y,d));CHECK(std::abs(x-.4f)<.001f&&std::abs(y-.1f)<.001f);
            hand_panel_publish_personal(6,hidden);
        }
        // Handed anatomical basis: palm normals oppose; up follows the thumb.
        auto rotate=[](const std::array<float,4>& q,float x,float y,float z) {
            const float tx=2*(q[1]*z-q[2]*y),ty=2*(q[2]*x-q[0]*z),tz=2*(q[0]*y-q[1]*x);
            return std::array<float,3>{x+q[3]*tx+q[1]*tz-q[2]*ty,y+q[3]*ty+q[2]*tx-q[0]*tz,z+q[3]*tz+q[0]*ty-q[1]*tx};
        };
        for(unsigned hand=0;hand<2;++hand)for(bool palm:{false,true}) {
            const auto q=ts3vr::hand_ui_grip_basis(hand,palm);
            const auto normal=rotate(q,0,0,1),up=rotate(q,0,1,0);
            CHECK(normal[0]==(((hand==0)==palm)?1:-1));CHECK(normal[1]==0 && normal[2]==0);
            CHECK(up[0]==0 && up[1]==0 && up[2]==(palm?-1:1));
        }
        for(unsigned hand=0;hand<2;++hand){
            const auto back=ts3vr::hand_ui_grip_basis(hand,false);
            const auto next=ts3vr::hand_ui_surface_basis(hand,0);
            const auto normal=rotate(next,0,0,1),original_normal=rotate(back,0,0,1);
            constexpr float sine60=.8660254038f;
            const auto up=rotate(next,0,1,0);
            const auto expected_up=rotate(back,hand==0?sine60:-sine60,.5f,0);
            for(unsigned axis=0;axis<3;++axis){
                CHECK(std::abs(normal[axis]-original_normal[axis])<.00001f);
                CHECK(std::abs(up[axis]-expected_up[axis])<.00001f);
            }
            CHECK(ts3vr::hand_ui_surface_basis(hand,1)==ts3vr::hand_ui_grip_basis(hand,true));
            CHECK(ts3vr::hand_ui_surface_basis(hand,2)==back);
        }
        std::vector<ts3vr::HandUiClipVertex> crossing{{-1,1,-1,0,0},{1,1,-1,1,0},{1,-1,1,1,1},{-1,-1,1,0,1}};
        auto clipped=ts3vr::hand_ui_clip_near(crossing);
        CHECK(clipped.size()==4);for(auto v:clipped){CHECK(v.z<=-.0201f);CHECK(v.u>=0 && v.u<=1 && v.v>=0 && v.v<=1);}
        for(auto& v:crossing)v.z=1;CHECK(ts3vr::hand_ui_clip_near(crossing).empty());
        for(auto& v:crossing)v.z=-1;CHECK(ts3vr::hand_ui_clip_near(crossing).size()==4);
        CHECK(ts3vr::hand_ui_depth(.1f)<ts3vr::hand_ui_depth(.5f));
        CHECK(ts3vr::hand_ui_depth(.5f)<ts3vr::hand_ui_depth(1.5f));
        const ts3vr::StockUiPiece wall{103,932,145,974};
        CHECK(ts3vr::stock_ui_wall_inset({111,945,131,965},wall));
        CHECK(!ts3vr::stock_ui_wall_inset({15,20,233,120},wall));
        CHECK(!ts3vr::stock_ui_wall_inset({102,940,127,959},wall));
        CHECK(!ts3vr::stock_ui_wall_inset(wall,wall));
        const auto connected=ts3vr::stock_ui_connected_pieces({{1,923,983,1080},{900,925,1592,1080},{1591,933,1613,961},{15,20,233,120}});
        CHECK(connected.size()==2);CHECK(connected[0].right==1613);CHECK(connected[0].top==923);
        const auto packed=ts3vr::stock_ui_pack_pieces(connected);CHECK(packed.height<.3f);CHECK(packed.width<=1.20001f);
        CHECK(packed.pieces.size()==2);CHECK(packed.pieces[1].source.top==20);
        CHECK(packed.pieces[1].y-packed.pieces[1].height*.5f>=packed.pieces[0].y+packed.pieces[0].height*.5f+.00799f);
        const float pixel_ratio=packed.pieces[0].width/(connected[0].right-connected[0].left);
        const auto grown=ts3vr::stock_ui_pack_pieces({{1,650,1613,1080},{15,20,233,120}},pixel_ratio);
        CHECK(std::abs(grown.pieces[0].width/1612-pixel_ratio)<.000001f);
        CHECK(grown.height>packed.height); // content grows without rescaling controls
        for(float yaw:{0.f,45.f,180.f}) {
            using namespace ts3vr;OpenXRControllerHandState h;
            const auto grip=ui_euler(10,yaw,25);h.grip.orientation_x=grip.x;h.grip.orientation_y=grip.y;h.grip.orientation_z=grip.z;h.grip.orientation_w=grip.w;
            h.aim=h.grip;h.aim.orientation_tracked=true;
            const auto pose=stock_hand_controller_pose(h);
            CHECK(ui_length(ui_rotate(pose.q,{0,-1,0})-ui_rotate(grip,{0,0,-1}))<.0001f);
            CHECK(ui_length(ui_rotate(pose.q,{1,0,0})-ui_rotate(grip,{1,0,0}))<.0001f);
            CHECK(std::abs(ui_length(ui_rotate(pose.q,{0,0,1}))-1)<.0001f);
        }
        const auto calibration_file=test_root/L"calibration-write-test.txt";
        ts3vr::HandUiCalibration saved,loaded;saved.surfaces[3]={.012f,-.02f,.03f,12,45,-10,.75f};
        const bool initial_calibration_saved=ts3vr::hand_ui_calibration_save(calibration_file,saved);
        if(!initial_calibration_saved){
            std::cerr<<"calibration fixture path="<<calibration_file.string()<<" win32="<<GetLastError()<<" skin="<<saved.skin_tone<<" elements="<<saved.elements.size()<<'\n';
            for(const auto& a:saved.surfaces)std::cerr<<a.x<<','<<a.y<<','<<a.z<<','<<a.pitch<<','<<a.yaw<<','<<a.roll<<','<<a.scale<<'\n';
            std::error_code fixture_error;std::filesystem::create_directories(calibration_file.parent_path(),fixture_error);
            std::cerr<<"fixture directory="<<fixture_error.message()<<'\n';
        }
        CHECK(initial_calibration_saved);
        CHECK(ts3vr::hand_ui_calibration_read(calibration_file,loaded));CHECK(loaded.surfaces[3].scale==.75f);
        saved.surfaces[1].yaw=88;CHECK(ts3vr::hand_ui_calibration_save(calibration_file,saved));
        CHECK(std::filesystem::exists(calibration_file.wstring()+L".bak"));
        saved.surfaces[1].scale=std::numeric_limits<float>::quiet_NaN();CHECK(!ts3vr::hand_ui_calibration_save(calibration_file,saved));
        CHECK(ts3vr::hand_ui_calibration_read(calibration_file,loaded));CHECK(loaded.surfaces[1].yaw==88);
        std::filesystem::remove(calibration_file);std::filesystem::remove(calibration_file.wstring()+L".bak");
        {
            using namespace ts3vr;
            // v1 migration preserves the user's exact effective quaternion.
            {std::ofstream old(calibration_file);old<<"TS3VR-HAND-UI 1\n0 0 0 0 -2 -2 154 .7\n1 0 0 0 0 0 0 .75\n2 0 0 0 0 0 -150 .8\n3 0 0 0 0 0 0 .85\n";}
            HandUiCalibration migrated;CHECK(hand_ui_calibration_read(calibration_file,migrated));
            const UiQuat old_basis{-.5f,-.5f,.5f,.5f};const auto qb=hand_ui_grip_basis(0,false);const auto& a=migrated.surfaces[0];
            const auto oldq=ui_mul(old_basis,ui_euler(-2,-2,154)),newq=ui_mul({qb[0],qb[1],qb[2],qb[3]},ui_euler(a.pitch,a.yaw,a.roll));
            CHECK(ui_length(ui_rotate(oldq,{.13f,.08f,.02f})-ui_rotate(newq,{.13f,.08f,.02f}))<.00001f);
            CHECK(migrated.surfaces[0].scale==.7f);std::filesystem::remove(calibration_file);
            for(float pitch:{-90.f,-89.f,0.f,89.f,90.f}){const auto q0=ui_euler(pitch,45,20);const auto e=ui_to_euler(q0);CHECK(ui_length(ui_rotate(q0,{1,2,3})-ui_rotate(ui_euler(e.x,e.y,e.z),{1,2,3}))<.0005f);}
            const auto q=ui_euler(12,36,-18);CHECK(ui_length(ui_rotate(ui_mirror_x(ui_mirror_x(q)),{1,2,3})-ui_rotate(q,{1,2,3}))<.0001f);
            CHECK(hand_panel_fade(1,-1,.016f)>0&&hand_panel_fade(0,1,.016f)<1);
            std::array<UiPanel,4> p{};p[0].valid=true;p[0].hand=0;p[0].dock.p={0,0,-.5f};p[0].pose=p[0].dock;p[0].scale=1;p[0].left=p[0].bottom=-.1f;p[0].right=p[0].top=.1f;p[1]=p[0];p[1].dock.p.z=-.6f;p[1].pose=p[1].dock;
            float x=0,y=0,d=0;CHECK(hand_panel_ray(p[0],{{0,0,0},{}},x,y,d));CHECK(std::abs(d-.5f)<.001f);
            CHECK(!hand_panel_ray(p[0],{{.2f,0,0},{}},x,y,d));
            OpenXRControllerSnapshot sample;sample.sample_complete=sample.session_focused=true;sample.reference_space_generation=99;sample.sequence=1;
            for(auto& h:sample.hands){h.aim.action_active=h.grip.action_active=true;h.aim.position_tracked=h.aim.orientation_tracked=h.grip.position_tracked=h.grip.orientation_tracked=true;}
            sample.hands[0].aim.position_x=sample.hands[0].grip.position_x=-1;
            sample.hands[1].aim.position_x=sample.hands[1].grip.position_x=.095f;
            auto& editing=hand_ui_calibration_edit();editing={};hand_panel_publish(p,{{0,42,0,0,.05f,.05f}},false);hand_panel_update(sample);
            CHECK(hand_panel_guards_world(1));CHECK(!hand_panel_blocks_input(1));
            // Normal play cannot grab a distant hand panel through an invisible ray.
            sample.sequence++;sample.hands[1].grip_pressed=true;hand_panel_update(sample);CHECK(!hand_panels()[0].detached);
            sample.sequence++;sample.hands[1].grip_pressed=false;hand_panel_update(sample);
            sample.hands[1].grip.position_z=sample.hands[0].grip.position_z=-.48f;
            sample.sequence++;sample.hands[1].grip_pressed=true;hand_panel_update(sample);CHECK(hand_panels()[0].detached&&hand_panels()[0].owner==1);CHECK(hand_panel_blocks_input(1));CHECK(hand_panels()[1].owner<0);
            sample.sequence++;sample.hands[1].grip.position_y=.003f;hand_panel_update(sample);CHECK(std::abs(hand_panels()[0].pose.p.y)<.00001f);
            sample.sequence++;sample.hands[1].grip.position_y=.2f;hand_panel_update(sample);CHECK(hand_panels()[0].pose.p.y<.2f);
            for(unsigned frame=0;frame<350;++frame){sample.sequence++;hand_panel_update(sample);}CHECK(std::abs(hand_panels()[0].pose.p.y-.2f)<.001f);
            sample.sequence++;sample.hands[1].grip_pressed=false;hand_panel_update(sample);CHECK(hand_panels()[0].detached&&hand_panels()[0].owner<0);
            sample.sequence++;sample.hands[1].aim.position_y=.2f;sample.hands[1].grip_pressed=true;hand_panel_update(sample);CHECK(hand_panels()[0].owner==1);
            sample.sequence++;sample.hands[0].aim.position_x=sample.hands[0].grip.position_x=-.095f;sample.hands[0].aim.position_y=sample.hands[0].grip.position_y=.2f;sample.hands[0].grip_pressed=true;hand_panel_update(sample);CHECK(hand_panels()[0].second==0);
            sample.sequence++;sample.hands[1].grip.position_x=.145f;sample.hands[0].grip.position_x=-.145f;hand_panel_update(sample);CHECK(hand_panels()[0].scale<1.5f);for(unsigned frame=0;frame<450;++frame){sample.sequence++;hand_panel_update(sample);}CHECK(hand_panels()[0].scale>1.5f&&hand_panels()[0].scale<1.6f);
            sample.sequence++;sample.hands[1].grip_pressed=false;hand_panel_update(sample);CHECK(hand_panels()[0].owner==0&&hand_panels()[0].second<0);
            sample.sequence++;sample.hands[0].grip_pressed=false;hand_panel_update(sample);CHECK(hand_panels()[0].detached&&hand_panels()[0].owner<0);
            sample.hands[0].aim.position_x=sample.hands[0].grip.position_x=-1;
            p[1].valid=false;
            // A recenter must retain a free panel rather than impersonate docking.
            const auto before_recenter=hand_panels()[0];sample.reference_space_generation++;sample.sequence++;
            hand_panel_update(sample);CHECK(hand_panels()[0].detached);CHECK(std::abs(hand_panels()[0].scale-before_recenter.scale)<.00001f);
            // A distant ray remains UI-only. Neither first nor second Grip
            // can steal God manipulation, even when both rays cross the rim.
            auto& remote=const_cast<UiPanel&>(hand_panels()[0]);remote.pose={{0,0,-1},{}};remote.placing=remote.docking=false;remote.scale=1;
            for(unsigned h=0;h<2;++h){auto& hand=sample.hands[h];hand.aim.position_x=hand.grip.position_x=h?.095f:-.095f;
                hand.aim.position_y=hand.grip.position_y=0;hand.aim.position_z=hand.grip.position_z=0;hand.grip_pressed=false;}
            sample.sequence++;hand_panel_update(sample);CHECK(hand_panel_pointers()[1].grabbable);CHECK(hand_panel_ray_visible(1));
            UiVec feedback{};CHECK(hand_panel_border_contact(0,1,feedback));CHECK(ui_length(feedback-UiVec{.095f,0,0})<.00001f);
            for(auto& hand:sample.hands)hand.grip_pressed=true;
            sample.sequence++;hand_panel_update(sample);CHECK(hand_panels()[0].owner<0&&hand_panels()[0].second<0);
            const auto remote_position=hand_panels()[0].pose.p;
            for(unsigned f=0;f<30;++f){sample.sequence++;hand_panel_update(sample);}
            CHECK(ui_length(hand_panels()[0].pose.p-remote_position)<.001f);CHECK(hand_panels()[0].scale==1);
            // A preceding physical grab must not seed the next remote point.
            for(auto& hand:sample.hands)hand.grip_pressed=false;
            sample.hands[0].aim.position_x=sample.hands[0].grip.position_x=-1;
            sample.hands[1].aim.position_x=-.095f;
            sample.sequence++;hand_panel_update(sample);CHECK(hand_panel_border_contact(0,1,feedback));CHECK(ui_length(feedback-UiVec{-.095f,0,0})<.00001f);
            // While a movable object touches the pads, the far border cannot
            // seize the trigger. Keep that decision until a new press.
            sample.hands[1].trigger_pressed=true;sample.sequence++;
            hand_panel_update(sample,false,HandPanelScope::Gameplay,
                [](const OpenXRControllerSnapshot&,unsigned h){return h==1;});
            CHECK(hand_panels()[0].owner<0);
            sample.sequence++;hand_panel_update(sample);CHECK(hand_panels()[0].owner<0);
            sample.hands[1].trigger_pressed=false;sample.sequence++;hand_panel_update(sample);
            sample.hands[1].trigger_pressed=true;sample.sequence++;hand_panel_update(sample);CHECK(hand_panels()[0].owner==1);
            sample.hands[1].aim.position_y=.10f;
            for(unsigned f=0;f<350;++f){sample.sequence++;hand_panel_update(sample);CHECK(hand_panel_border_contact(0,1,feedback));CHECK(ui_length(feedback-UiVec{-.095f,0,0})<.00001f);}
            CHECK(hand_panels()[0].pose.p.y>.09f);
            sample.hands[1].trigger_pressed=false;sample.sequence++;hand_panel_update(sample);
            remote.pose={{0,0,-1},{}};remote.placing=remote.docking=false;
            for(unsigned h=0;h<2;++h){sample.hands[h].aim.position_x=sample.hands[h].grip.position_x=h?.095f:-.095f;sample.hands[h].aim.position_y=0;}
            // The same real rim remains movable/scalable at physical contact.
            for(auto& hand:sample.hands){hand.grip_pressed=false;hand.grip.position_z=-1.f;}
            sample.sequence++;hand_panel_update(sample);
            sample.hands[1].grip_pressed=true;sample.sequence++;hand_panel_update(sample);CHECK(hand_panels()[0].owner==1);
            sample.hands[0].grip_pressed=true;sample.sequence++;hand_panel_update(sample);CHECK(hand_panels()[0].second==0);
            sample.hands[0].grip.position_x=-.15f;sample.hands[1].grip.position_x=.15f;
            for(unsigned f=0;f<400;++f){sample.sequence++;hand_panel_update(sample);}
            CHECK(hand_panels()[0].scale>1.4f);CHECK(std::abs(hand_panels()[0].pose.p.z-remote_position.z)<.002f);
            for(auto& hand:sample.hands)hand.grip_pressed=false;
            sample.sequence++;hand_panel_update(sample);
            // Explicit fresh authoring fixture. A reference-space event is no
            // longer (incorrectly) usable as a reset of player panel state.
            const_cast<UiPanel&>(hand_panels()[0])=p[0];
            sample.hands[1].grip.position_z=sample.hands[0].grip.position_z=-.48f;
            // Calibration owns input entirely; Trigger changes only local XY.
            sample.reference_space_generation++;sample.sequence++;sample.hands[1].aim.position_x=sample.hands[1].grip.position_x=0;sample.hands[1].grip.position_y=0;sample.hands[1].aim.position_y=0;
            editing.active=true;hand_panel_publish(p,{{0,42,0,0,.05f,.05f}},false);hand_panel_update(sample);CHECK(hand_panel_blocks_input(0)&&hand_panel_blocks_input(1));
            sample.sequence++;sample.hands[1].trigger_pressed=true;hand_panel_update(sample);CHECK(editing.selected_element==42);
            sample.sequence++;sample.hands[1].aim.position_x=.02f;hand_panel_update(sample);CHECK(hand_ui_calibration_element(0,42).x>.004f && hand_ui_calibration_element(0,42).x<.007f);CHECK(hand_ui_calibration_element(0,42).y==0);
            CHECK(hand_ui_calibration_save(calibration_file,editing));HandUiCalibration restored;CHECK(hand_ui_calibration_read(calibration_file,restored));CHECK(restored.elements.size()==1&&restored.elements[0].id==42);
            std::filesystem::remove(calibration_file);editing={};
            sample.reference_space_generation++;sample.sequence++;sample.hands[1].trigger_pressed=false;sample.hands[1].grip_pressed=false;
            sample.hands[1].aim.position_x=sample.hands[1].grip.position_x=0;sample.hands[1].aim.position_y=sample.hands[1].grip.position_y=0;
            editing.active=true;hand_panel_publish(p,{{0,42,0,0,.05f,.05f}},false);hand_panel_update(sample);
            sample.sequence++;sample.hands[1].grip_pressed=true;hand_panel_update(sample);CHECK(editing.selected_element==42);CHECK(!hand_panels()[0].detached);
            sample.sequence++;sample.hands[1].grip.position_x=.1f;hand_panel_update(sample);
            CHECK(hand_ui_calibration_element(0,42).scale>1);CHECK(ui_length(hand_panels()[0].pose.p-p[0].dock.p)<.001f);
            CHECK(hand_panel_dock_proximity(0)==0);editing.active=false;sample.sequence++;hand_panel_update(sample);
            CHECK(!hand_panels()[0].detached&&hand_panels()[0].owner<0);CHECK(hand_panel_blocks_input(1));
            sample.hands[1].grip_pressed=false;sample.sequence++;hand_panel_update(sample);editing={};
            sample.reference_space_generation++;sample.sequence++;sample.hands[1].aim.position_x=-.04f;sample.hands[1].aim.position_y=0;
            editing.active=true;hand_panel_publish(p,{{0,42,-.04f,0,.04f,.04f},{0,99,.02f,0,.04f,.04f}},false);hand_panel_update(sample);
            sample.hands[1].trigger_pressed=true;sample.sequence++;hand_panel_update(sample);
            sample.hands[1].aim.position_x=0;sample.sequence++;hand_panel_update(sample);CHECK(hand_ui_calibration_element(0,99).x>.015f);
            sample.hands[1].aim.position_x=-.04f;sample.sequence++;hand_panel_update(sample);CHECK(std::abs(hand_ui_calibration_element(0,99).x)<.0001f);
            sample.hands[1].trigger_pressed=false;sample.sequence++;hand_panel_update(sample);
            editing.skin_tone=.6f;const auto preserved_surface=editing.surfaces[0].scale;hand_ui_calibration_action(4);CHECK(std::abs(editing.skin_tone-.55f)<.0001f);
            hand_ui_calibration_action(0);CHECK(editing.elements.empty());CHECK(editing.surfaces[0].scale==preserved_surface);editing={};
            std::array<StockHandMesh,2> hands;CHECK(stock_hand_mesh_read("runtime/bin/ts3vr-stock-hands.bin",hands));CHECK(hands[0].triangles.size()==722&&hands[1].triangles.size()==722);
            for(unsigned h=0;h<2;++h){const auto& mesh=hands[h];const auto& v=mesh.vertices[mesh.index_tip];
                CHECK(ui_length(UiVec{v.x,v.y,v.z}-stock_hand_neutral_tip(h))<.00001f);
                // Independent per-influence reference for asymmetric curls. A mistake
                // in the joint table can preserve the neutral pose and tip tests.
                const std::array<float,5> curls{.21f,.95f,.73f,.02f,1.14f};
                const auto rotations=stock_hand_rotations(mesh,curls);
                for(const auto& vertex:mesh.vertices){
                    UiVec position{},normal{};
                    for(unsigned k=0;k<4;++k){
                        const auto weight=vertex.weights[k];
                        if(weight<=0)continue;
                        UiVec point{vertex.x,vertex.y,vertex.z},n{vertex.nx,vertex.ny,vertex.nz};
                        for(unsigned bone=vertex.bones[k];bone;--bone){
                            const auto finger=(bone-1)/3,part=(bone-1)%3;
                            const float angle=curls[finger]*(part==0?58.f:68.f)*.00872664626f;
                            const auto axis=mesh.axes[bone],pivot=mesh.pivots[bone];
                            const float t=std::sin(angle);
                            const UiQuat q{axis.x*t,axis.y*t,axis.z*t,std::cos(angle)};
                            point=pivot+ui_rotate(q,point-pivot);
                            n=ui_rotate(q,n);
                            if(part==0)break;
                        }
                        position=position+point*weight;
                        normal=normal+n*weight;
                    }
                    const float length=std::max(.001f,ui_length(normal));
                    const auto posed=stock_hand_deform(mesh,vertex,rotations);
                    CHECK(ui_length(UiVec{posed.x,posed.y,posed.z}-position)<.000001f);
                    CHECK(ui_length(UiVec{posed.nx,posed.ny,posed.nz}-UiVec{normal.x/length,normal.y/length,normal.z/length})<.000001f);
                }
                auto rest=stock_hand_deform(mesh,v,h,{});CHECK(ui_length(UiVec{rest.x-v.x,rest.y-v.y,rest.z-v.z})<.00001f);
                const auto bent=stock_hand_deform(mesh,v,h,{0,1,0,0,0});stock_hand_publish_tip(h,{bent.x,bent.y,bent.z});CHECK(ui_length(stock_hand_touch_tip(h)-UiVec{bent.x,bent.y,bent.z})<.00001f);stock_hand_publish_tip(h,stock_hand_neutral_tip(h));CHECK(v.y<-.1f);CHECK(bent.y>v.y+.04f);CHECK(h==0?bent.x>v.x+.02f:bent.x<v.x-.02f);
                for(const auto& vertex:mesh.vertices){const auto posed=stock_hand_deform(mesh,vertex,h,{1,1,1,1,1});CHECK(std::isfinite(posed.x)&&std::isfinite(posed.nx));CHECK(ui_length({posed.x,posed.y,posed.z})<.35f);}
            }
            // Player workspaces share real geometry/manipulation but never index
            // one of the four saved hand calibrations. A modal guards world misses.
            UiPanel workspace;workspace.valid=true;workspace.hand=2;workspace.detached=true;
            workspace.pose.p={0,1.2f,-.85f};workspace.left=-.4f;workspace.right=.4f;
            hand_panel_publish_personal(4,workspace);CHECK(hand_panels()[4].valid&&hand_panels()[4].hand==2);
            hand_panel_set_modal(true);sample.sequence++;hand_panel_update(sample);
            CHECK(hand_panel_guards_world(0)&&hand_panel_guards_world(1));
            hand_panel_set_modal(false);hand_panel_publish_personal(4,{});CHECK(!hand_panels()[4].valid);
            const auto elevated_strip=hand_panel_personal_placement({{0,.10f,-.52f},{}},{});
    CHECK(elevated_strip.q.x>.075f);
    const auto near_keys=hand_panel_personal_placement({{0,-.35f,-.32f},{}},{},{},{},.29f);
    CHECK(std::abs(near_keys.p.z+.32f)<.001f);
    const auto place=hand_panel_personal_placement({{.7f,1.2f,-.3f},ui_euler(45,13,67)},{0,1.6f,0});
            const auto right=ui_rotate(place.q,{1,0,0}),normal=ui_rotate(place.q,{0,0,1});CHECK(std::abs(right.y)<.00001f);CHECK(normal.x*place.p.x+normal.z*place.p.z<0);
            for(float az:{-154.f,0.f,86.f}){
                const auto heading=ui_euler(0,az,0);
                for(float dx:{-.05f,0.f,.05f,-.25f,.25f}){
                    const auto center=ui_rotate(heading,{dx,0,-.60f});
                    const auto snapped=hand_panel_personal_placement({center,{}},{},{},heading);
                    CHECK(ui_length(snapped.p-center)<.0001f);
                    const auto forward=ui_rotate(snapped.q,{0,0,1});
                    CHECK(ui_dot(forward,std::abs(dx)<.06f?ui_rotate(heading,{0,0,1}):ui_unit(center*(-1.f)))>.99999f);
                }
            }
            {
                const auto eye=UiPose{{.25f,1.71f,-.37f},ui_euler(0,37,0)};
                UiPanel keys;keys.valid=true;keys.top=.11f;keys.bottom=-.11f;
        keys.pose=ui_compose(eye,{{0,-.577f,-.58f},ui_euler(-35,0,0)});
        UiPanel strip;strip.valid=true;strip.bottom=-.131f;strip.scale=.58571f;
                strip.pose=ui_compose(eye,hand_panel_studio_footer());
                CHECK(!hand_panel_typing_gap(strip,keys,eye,false));
                strip.pose=ui_compose(eye,{{0,-.40183f,-.53166f},ui_euler(-32,0,0)});
                strip.owner=0;CHECK(!hand_panel_typing_gap(strip,keys,eye,false));
                strip.owner=-1;CHECK(hand_panel_typing_gap(strip,keys,eye,false));
                CHECK(std::abs(ui_length(strip.pose.p-eye.p)-.6664306f)<.00001f);
                CHECK(strip.scale==.58571f && !hand_panel_typing_gap(strip,keys,eye,false));
            }
            const auto low_flat=hand_panel_personal_placement({{0,.95f,-.7f},{}},{0,1.6f,0});
            CHECK(ui_rotate(low_flat.q,{0,0,1}).y>.4f);
            const auto low_tilt=hand_panel_personal_placement({{0,.95f,-.7f},ui_euler(-30,0,25)},{0,1.6f,0});
            const auto low_normal=ui_rotate(low_tilt.q,{0,0,1});
            CHECK(low_normal.y>.4f&&low_normal.y<.54f);
            CHECK(std::abs(ui_rotate(low_tilt.q,{1,0,0}).y)<.00001f); // no roll
            const auto high=hand_panel_personal_placement({{0,1.95f,-.7f},{}},{0,1.6f,0});
            CHECK(ui_rotate(high.q,{0,0,1}).y<-.35f);
            const auto normal_height=hand_panel_personal_placement({{0,1.42f,-.7f},ui_euler(-30,0,0)},{0,1.6f,0});
            CHECK(std::abs(ui_rotate(normal_height.q,{0,0,1}).y)<.07f);
            const UiVec stock_center{.48f,-.04f,0};
            const auto offcentre=hand_panel_personal_placement({{-.2f,1.4f,-.8f},{}},{0,1.6f,0},stock_center);
            const auto world_centre=offcentre.p+ui_rotate(offcentre.q,stock_center);
            const auto to_head=UiVec{-world_centre.x,0,-world_centre.z};
            const auto facing=ui_rotate(offcentre.q,{0,0,1});
            CHECK(ui_dot(ui_unit(to_head),ui_unit(UiVec{facing.x,0,facing.z}))>.999f);
            // A held Trigger cannot become a new gameplay press when F8 exits.
            editing.active=true;sample.sequence++;hand_panel_update(sample);editing.active=false;sample.sequence++;hand_panel_update(sample);CHECK(hand_panel_blocks_input(1));
            sample.sequence++;hand_panel_update(sample);CHECK(hand_panel_blocks_input(1));
            // Semantic groups translate together and cannot tunnel through a neighbour.
            editing={};hand_panel_publish(p,{{1,0x8FEFFA0F,0,.03f,.04f,.024f},{1,0x8FEFFA10,0,-.03f,.04f,.024f},{1,99,.09f,0,.04f,.10f}},false);
            CHECK(hand_panel_element_at(1,0,0)==0x8FEFFA0F); // group gap belongs to the group
            CHECK(hand_panel_element_at(1,0,0,true)==0); // deliberate individual mode
            CHECK(hand_panel_layout_move(1,0x8FEFFA0F,.08f,0));
            const auto upper=hand_ui_calibration_element(1,0x8FEFFA0F),lower=hand_ui_calibration_element(1,0x8FEFFA10);
            CHECK(std::abs(upper.x-lower.x)<.00001f);CHECK(std::abs(upper.x-.08f)<.001f);
            const auto pushed=hand_ui_calibration_element(1,99);CHECK(pushed.x>.025f);CHECK(pushed.x<.04f);
            CHECK(hand_panel_layout_move(1,0x8FEFFA0F,.05f,0));
            for(const auto& a:hand_panel_elements())for(const auto& b:hand_panel_elements())if(a.id!=b.id&&a.panel==b.panel)
                CHECK(std::abs(a.x-b.x)>=(a.width+b.width)*.5f+.00068f||std::abs(a.y-b.y)>=(a.height+b.height)*.5f+.00068f);
            editing={};hand_panel_publish(p,{{1,10,0,0,.04f,.04f},{1,11,.10f,.002f,.04f,.04f}},false);
            CHECK(hand_panel_layout_move(1,10,.01f,0,true));CHECK(std::abs(hand_ui_calibration_element(1,10).y-.002f)<.00001f);
            CHECK(hand_panel_layout_scale(1,10,1.5f,true));CHECK(std::abs(hand_panel_elements()[0].width-.06f)<.00001f);
            editing.skin_tone=.72f;CHECK(hand_ui_calibration_save(calibration_file,editing));HandUiCalibration v3;
            CHECK(hand_ui_calibration_read(calibration_file,v3));CHECK(std::abs(v3.skin_tone-.72f)<.00001f);CHECK(v3.elements[0].scale==1.5f);
            std::filesystem::remove(calibration_file);
            editing={};
            hand_panel_publish(p,{{1,0x8FEFFA0F,0,.018f,.06f,.034f},{1,0x8FEFFA10,0,-.018f,.06f,.034f}},false);
            CHECK(hand_panel_layout_scale(1,0x8FEFFA0F,.5f));
            CHECK(hand_panel_elements()[0].y-hand_panel_elements()[1].y>=.01769f);
            CHECK(std::abs(hand_panel_elements()[0].y+hand_panel_elements()[1].y)<.00001f);
            editing={};

            for(const auto dims:{std::array<float,2>{155,157},{1410,155},{1410,610},{504,258}}){
                const auto fit=hand_ui_fit_content(dims[0],dims[1],1.2f,.54f,1);
                CHECK(fit[0]<=1.17601f&&fit[1]<=.51601f);
                CHECK(std::abs(fit[0]/fit[1]-dims[0]/dims[1])<.0001f);
                CHECK(fit[0]<=dims[0]/850.f+.00001f);
            }
            // Simultaneous Grip edges: the anchor hand joins on the next
            // sample after the other hand has detached its slot.
            sample.reference_space_generation++;sample.sequence++;
            for(unsigned h=0;h<2;++h){auto& hand=sample.hands[h];hand.grip_pressed=hand.trigger_pressed=false;
                hand.aim.position_x=hand.grip.position_x=h?.095f:-.095f;hand.aim.position_y=hand.grip.position_y=0;
                hand.grip.orientation_x=hand.grip.orientation_y=hand.grip.orientation_z=0;hand.grip.orientation_w=1;}
            hand_panel_publish(p,{},false);hand_panel_update(sample);
            sample.hands[0].grip_pressed=sample.hands[1].grip_pressed=true;sample.sequence++;hand_panel_update(sample);
            sample.sequence++;hand_panel_update(sample);CHECK(hand_panels()[0].owner==1&&hand_panels()[0].second==0);
            sample.hands[0].grip_pressed=false;sample.sequence++;hand_panel_update(sample);
            hand_panel_set_head({0,0,0});sample.hands[1].grip.position_y=.20f;
            const auto held_q=ui_euler(0,0,35);sample.hands[1].grip.orientation_z=held_q.z;sample.hands[1].grip.orientation_w=held_q.w;
            for(unsigned frame=0;frame<200;++frame){sample.sequence++;hand_panel_update(sample);}
            CHECK(!hand_panels()[0].placing);CHECK(std::abs(ui_rotate(hand_panels()[0].pose.q,{0,1,0}).x)>.3f);
            const auto release_q=hand_panels()[0].pose.q;sample.hands[1].grip_pressed=false;sample.sequence++;hand_panel_update(sample);
            CHECK(hand_panels()[0].placing);CHECK(ui_length(ui_rotate(release_q,{0,1,0})-ui_rotate(hand_panels()[0].pose.q,{0,1,0}))<.00001f);
            hand_panel_publish(p,{},false);CHECK(std::abs(ui_rotate(hand_panels()[0].pose.q,{0,1,0}).x)>.1f);

        }
        using ts3vr::HandUiPresentationItem;
        std::vector<HandUiPresentationItem> items(6);
        items[0].id=0x47E97A01;items[0].enabled=true;items[0].selected=true;items[0].aspect=.9f;items[0].label=L"Pause";
        items[1].id=0x47E97A06;items[1].caption=L"So. 08:08";items[1].aspect=5.076923f;
        items[2].id=0x8FEFFA0F;items[2].enabled=true;items[2].aspect=1.764706f;
        items[3].id=0x8FEFFA10;items[3].aspect=1.764706f;
        items[4].id=0x06F5B840;items[4].enabled=true;items[4].aspect=2.133333f;
        items[4].fill=.46f;items[4].fill_color=0xff2fd22f;items[4].background_color=0xffcbd9db;
        items[4].label=L"Sehr gut";
        items[5].id=0x54535047;items[5].enabled=true;items[5].aspect=8.0f/7.0f;
        items[5].page_id=0x1BA48C01;items[5].label=L"Simologie";
        const uint32_t stock_order[]{0x1BA48C01,0x1BA48C05,0x1BA48C02,0x1BA48C03,
            0x1BA48C06,0x1BA48C07,0x1BA48C04,0x1BA48C08};
        items[5].page_tab_count=8;
        for(uint32_t i=0;i<8;++i){items[5].page_tabs[i].id=stock_order[i];items[5].page_tabs[i].enabled=true;}
        items[5].page_row_count=2;items[5].page_rows[0]=L"Marley Williams";
        items[5].page_rows[1]=L"Favoriten";
        for(float& value:items[5].page_row_fills)value=-1.0f;
        const auto original=items;
        std::vector<uint32_t> pixels;uint32_t width=0,height=0;
        CHECK(ts3vr::hand_ui_presentation_pixels(items,pixels,width,height));
        CHECK(items==original); // Painter cannot mutate the Stock snapshot.
        CHECK(width==1024 && height==4096);
        const auto pixel=[&](uint32_t x,uint32_t y){return Gdiplus::Color(pixels[y*width+x]);};
        CHECK(pixel(0,0).GetAlpha()==0);
        // A selected Pause control retains red in the actual glyph or legacy fallback.
        unsigned pause_red=0;
        for(unsigned y=1;y<250;++y)for(unsigned x=1;x<255;++x) {
            const auto c=pixel(x,y);
            if(c.GetAlpha()>200 && c.GetR()>c.GetG()+45 && c.GetR()>c.GetB()+35)++pause_red;
        }
        CHECK(pause_red>60);
        CHECK(pixel(128,270).GetAlpha()>0); // tall tile not clipped at 256
        CHECK(pixel(384,100).GetAlpha()==0); // no rectangle tail
        CHECK(pixel(60,512+78).GetG()>pixel(60,512+78).GetR());
        CHECK(pixel(512,3072+880).GetAlpha()>0); // fixed composite page extent
        CHECK(pixel(0,3072).GetAlpha()==0); // transparent outer corner
        {
            // Stacked clock/funds share spare width, but either can update
            // independently without clearing its neighbour in the dirty painter.
            auto clock=items[1],funds=items[1];
            funds.id=0x8FEFFA05;funds.caption=L"10.122 §";
            std::vector<HandUiPresentationItem> readouts{clock,funds};
            std::vector<uint32_t> full,partial;
            uint32_t w=0,h=0;
            CHECK(ts3vr::hand_ui_presentation_incremental_pixels(readouts,partial,w,h));
            CHECK(Gdiplus::Color(partial[40*w+375]).GetAlpha()>0);
            CHECK(Gdiplus::Color(partial[(256+40)*w+375]).GetAlpha()>0);
            for(size_t i=0;i<readouts.size();++i) {
                readouts[i].caption+=L"1";
                CHECK(ts3vr::hand_ui_presentation_incremental_pixels(readouts,partial,w,h));
                CHECK(ts3vr::hand_ui_presentation_pixels(readouts,full,w,h));
                CHECK(full==partial);
            }
        }
        // The active folder is opaque continuously across the former gap.
        for(uint32_t y=20;y<180;++y)CHECK(pixel(123,3072+y).GetAlpha()>240);
        // Every Stock tab can move the selected tongue without changing the
        // content body, including empty pages; the painter never owns selection.
        for(uint32_t selected=0;selected<8;++selected) {
            items=original;items[5].page_id=stock_order[selected];items[5].page_row_count=0;
            const auto snapshot=items;
            CHECK(ts3vr::hand_ui_presentation_pixels(items,pixels,width,height));
            CHECK(items==snapshot);
            CHECK(pixel(512,3072+880).GetAlpha()>240);
            for(uint32_t tab=0;tab<8;++tab) {
                const auto marker=pixel(123+111*tab,3072+22);
                CHECK((marker.GetAlpha()>240 && marker.GetG()>marker.GetR()+40)==(tab==selected));
            }
        }
        items=original;
        items[5].page_id=0x1BA48C08;items[5].page_row_count=6;
        for(uint32_t i=0;i<6;++i) {
            items[5].page_rows[i]=L"Native meter test fixture";
            items[5].page_row_fills[i]=.25f;
            items[5].page_row_fill_colors[i]=0xff10aa55;
        }
        const auto meter_snapshot=items;
        CHECK(ts3vr::hand_ui_presentation_pixels(items,pixels,width,height));
        CHECK(items==meter_snapshot);
        bool found_native_meter=false;
        for(uint32_t y=3072+280;y<3072+440;++y) {
            if(pixel(150,y).GetValue()!=0xff10aa55)continue;
            found_native_meter=true;
            CHECK(pixel(700,y).GetValue()!=0xff10aa55); // not a falsely full bar
        }
        CHECK(found_native_meter); // exact copied Stock color survives wrapping layout
        CHECK(ts3vr::hand_ui_presentation_max_scroll(items[5])==0); // six Needs fit 2x3
        const auto localized_before=pixels;
        items[5].page_rows[0]=L"Faim";items[5].page_rows[1]=L"Vessie";
        const auto french_snapshot=items;
        CHECK(ts3vr::hand_ui_presentation_pixels(items,pixels,width,height));
        CHECK(items==french_snapshot && pixels!=localized_before);
        items=original;items[5].page_row_count=0;items[5].page_id=0x1BA48C03;
        for(uint32_t i=0;i<40;++i)items[5].append_page_row(L"Localized layout fixture "+std::to_wstring(i));
        const float overflow=ts3vr::hand_ui_presentation_max_scroll(items[5]);
        CHECK(overflow>2000 && items[5].page_row_count==40);
        CHECK(ts3vr::hand_ui_presentation_pixels(items,pixels,width,height));
        const auto first_view=pixels;
        items[5].view_scroll_y=overflow;
        const auto last_view_snapshot=items;
        CHECK(ts3vr::hand_ui_presentation_pixels(items,pixels,width,height));
        CHECK(items==last_view_snapshot && pixels!=first_view);
        const auto regions=ts3vr::hand_ui_presentation_row_regions(items[5]);
        CHECK(!regions.empty()&&regions.front().row>0&&regions.back().row==39);
        for(const auto& r:regions){CHECK(r.y>=265&&r.y+r.height<=870.001f);CHECK(r.width>0&&r.height>0);}

        CHECK(pixel(512,3072+880).GetAlpha()>240); // outer size is invariant
        items=original;items[5].page_id=0x1BA48C03;items[5].page_row_count=1;
        items[5].page_rows[0]=L"A localized native paragraph must retain all of its words inside the stable page. "
            L"It wraps across several lines instead of silently shortening the content to a two-line preview. "
            L"The final sentence must remain readable in the same panel.";
        CHECK(ts3vr::hand_ui_presentation_pixels(items,pixels,width,height));
        bool wrapped_ink=false;
        for(uint32_t y=3072+370;y<3072+500;++y)
            for(uint32_t x=80;x<940;++x) {
                const auto c=pixel(x,y);
                if(c.GetAlpha()>240 && c.GetR()<80 && c.GetG()<145 && c.GetB()<180)wrapped_ink=true;
            }
        CHECK(wrapped_ink); // text beyond two lines, not just a taller blank card
        // A live original page supplies its rows and hit regions directly. Its
        // metadata may still describe many items when there are no atlas cells.
        items[5].browser_detail=true;
        items[5].native_detail_content=true;
        CHECK(ts3vr::hand_ui_presentation_row_regions(items[5]).empty());
        CHECK(ts3vr::hand_ui_presentation_max_scroll(items[5])==0);
        CHECK(ts3vr::hand_ui_presentation_pixels(items,pixels,width,height));
        const auto native_chrome=pixels;
        const uint32_t browser_bottom=uint32_t(ts3vr::sim_browser_detail_height);
        // Sample the blue body inside the wider translucent original bevel.
        CHECK(pixel(512,3072+browser_bottom-24).GetAlpha()>240);
        CHECK(pixel(512,3072+browser_bottom+8).GetAlpha()==0);
        items[5].append_page_row(L"Drawn by the live Stock page");
        CHECK(ts3vr::hand_ui_presentation_pixels(items,pixels,width,height));
        CHECK(pixels==native_chrome);
        items[5].page_id=0x1BA48C08;
        items[5].native_detail_content=false;
        items[5].page_row_count=6;
        for (unsigned row=0; row<6; ++row) items[5].motive_slots[row]=row;
        CHECK(ts3vr::hand_ui_presentation_max_scroll(items[5])==0);
        const auto needs_regions=ts3vr::hand_ui_presentation_row_regions(items[5]);
        CHECK(needs_regions.size()==6);
        CHECK(needs_regions.back().height==133.f);
        CHECK(ts3vr::hand_ui_presentation_pixels(items,pixels,width,height));
        CHECK(pixel(512,3072+browser_bottom-24).GetAlpha()>240);
        CHECK(pixel(512,3072+browser_bottom+8).GetAlpha()==0);
        // Known trailing Stock keyboard bindings are omitted while the
        // localized control wording remains otherwise byte-for-byte intact.
        items=original;items[0].label=L"Live-Modus - F1";
        CHECK(ts3vr::hand_ui_presentation_pixels(items,pixels,width,height));
        const auto binding_suffix_pixels=pixels;
        items[0].label=L"Live-Modus";
        CHECK(ts3vr::hand_ui_presentation_pixels(items,pixels,width,height));
        CHECK(pixels==binding_suffix_pixels);
        CHECK(ts3vr::hand_ui_visible_stock_label(L"Inventar - I")==L"Inventar");
        CHECK(ts3vr::hand_ui_visible_stock_label(L"Inventaire - I")==L"Inventaire");
        CHECK(ts3vr::hand_ui_visible_stock_label(L"Annahme - Inhalt")==L"Annahme - Inhalt");

        // Household artwork is copied from a Stock UIImage and can carry the
        // exact Stock Selected state without a local Sim selection model.
        items=original;items[0].id=0x54534801;items[0].aspect=1;items[0].selected=true;
        auto portrait=std::make_shared<ts3vr::HandUiImagePixels>();
        portrait->width=2;portrait->height=2;portrait->argb.assign(4,0xffd2691e);
        items[0].image=portrait;
        const auto household_snapshot=items;
        CHECK(ts3vr::hand_ui_presentation_pixels(items,pixels,width,height));
        CHECK(items==household_snapshot);
        // The live Stock skin applies its portrait transfer at paint time;
        // the stock-free fallback still presents the untouched source pixels.
        bool found_portrait=false;
        for(uint32_t y=15;y<240;++y)for(uint32_t x=15;x<240;++x)
            if(const auto colour=pixel(x,y).GetValue();colour==0xffd2691e || colour==0xffb0350a)
                found_portrait=true;
        CHECK(found_portrait);
        {
            // The live atlas also contains eight navigation descriptors and
            // the Sim page. A full portrait column must share the same atlas.
            std::vector<HandUiPresentationItem> live(18,original[0]);
            for(const auto id:stock_order) {
                HandUiPresentationItem category;
                category.id=id;
                live.push_back(category);
            }
            live.push_back(original[5]);
            auto member=household_snapshot[0];
            for(uint32_t i=0;i<6;++i) {
                member.id=0x54534801+i;
                live.push_back(member);
            }
            std::vector<uint32_t> six,full,partial;
            uint32_t w=0,h=0;
            CHECK(ts3vr::hand_ui_presentation_pixels(live,six,w,h));
            for(uint32_t i=6;i<8;++i) {
                member.id=0x54534801+i;
                live.push_back(member);
            }
            CHECK(ts3vr::hand_ui_presentation_pixels(live,full,w,h));
            CHECK(std::equal(six.begin()+3072*w,six.end(),full.begin()+3072*w));
            for(const uint32_t x:{640u,896u}) {
                CHECK(six[2432*w+x]==0);
                CHECK(full[2432*w+x]!=0); // Lower half of an existing portrait cell.
            }
            CHECK(ts3vr::hand_ui_presentation_incremental_pixels(live,partial,w,h));
            CHECK(full==partial);
            live.back().selected=false;
            live[live.size()-4].selected=false; // Repaint the tile immediately above an overflow portrait.
            CHECK(ts3vr::hand_ui_presentation_incremental_pixels(live,partial,w,h));
            CHECK(ts3vr::hand_ui_presentation_pixels(live,full,w,h));
            CHECK(full==partial);
        }
        items=original;
        items[0].aspect=std::numeric_limits<float>::quiet_NaN();
        CHECK(!ts3vr::hand_ui_presentation_pixels(items,pixels,width,height));
        items=original;items[4].fill=2;
        CHECK(!ts3vr::hand_ui_presentation_pixels(items,pixels,width,height));
        items=original;items[5].page_row_count=7;
        CHECK(!ts3vr::hand_ui_presentation_pixels(items,pixels,width,height));
        items=original;items[5].page_tab_count=9;
        CHECK(!ts3vr::hand_ui_presentation_pixels(items,pixels,width,height));
        items.assign(26,original[0]);items.back()=original[5];
        CHECK(!ts3vr::hand_ui_presentation_pixels(items,pixels,width,height)); // atlas overlap
        items.assign(33,original[0]);
        CHECK(!ts3vr::hand_ui_presentation_pixels(items,pixels,width,height));
        CHECK(!ts3vr::hand_ui_presentation_update(nullptr,original));
        {
            using namespace ts3vr;
            std::vector<HandUiPresentationItem> entry(4);
            entry[0].id=entry_create;entry[0].caption=L"Erstelle einen Haushalt";
            entry[1].id=entry_move;entry[1].caption=L"Haushalt einziehen lassen";
            entry[2].id=entry_choose;entry[2].caption=L"Haushalt w\u00e4hlen";
            entry[3].id=entry_status;
            for(auto& button:entry){button.enabled=true;button.aspect=button.id==entry_status?entry_card_width/entry_card_height:entry_button_width/entry_button_height;}
            CHECK(hand_ui_presentation_pixels(entry,pixels,width,height));
            const auto normal=pixels;
            entry[1].highlighted=true;
            CHECK(hand_ui_presentation_pixels(entry,pixels,width,height));
            CHECK(pixels!=normal);
            const auto hover=pixels;
            entry[1].pressed=true;
            CHECK(hand_ui_presentation_pixels(entry,pixels,width,height));
            if(hand_ui_entry_art_ready())CHECK(pixels!=hover && pixels!=normal);
            entry[1].pressed=entry[1].highlighted=false;
            entry[1].enabled=false;
            CHECK(hand_ui_presentation_pixels(entry,pixels,width,height));
            if(hand_ui_entry_art_ready())CHECK(pixels!=normal);
            entry[1].enabled=true;
            CHECK(hand_ui_presentation_pixels(entry,pixels,width,height));
            CHECK(pixels==normal);
            entry[2].highlighted=true;
            CHECK(hand_ui_presentation_pixels(entry,pixels,width,height));
            if(hand_ui_entry_choice_art_ready())CHECK(pixels!=normal);
            const auto choose_hover=pixels;
            entry[2].pressed=true;
            CHECK(hand_ui_presentation_pixels(entry,pixels,width,height));
            if(hand_ui_entry_choice_art_ready())CHECK(pixels!=choose_hover && pixels!=normal);
            entry[2].pressed=entry[2].highlighted=false;
            CHECK(hand_ui_presentation_pixels(entry,pixels,width,height));
            CHECK(pixels==normal);
            float card_height=0;
            CHECK(!intro_card_texture(nullptr,IntroCard{L"",L"Test",true},card_height));
        }
        {
            using namespace ts3vr;
            hand_ui_calibration_edit().active=false;hand_panel_set_modal(false);
            for(unsigned i=4;i<hand_panel_count;++i){UiPanel empty;hand_panel_publish_personal(i,empty);}
            std::array<UiPanel,4> ps{};ps[0].valid=true;ps[0].hand=0;ps[0].pose.p={0,1,-.5f};ps[0].dock=ps[0].pose;
            hand_panel_publish(ps,{{0,0x8FEFFA0C,0,0,.06f,.04f}},false);
            OpenXRControllerSnapshot s;s.session_focused=s.sample_complete=true;s.reference_space_generation=901;
            for(auto& h:s.hands){h.grip.action_active=h.grip.position_tracked=h.grip.orientation_tracked=true;h.aim=h.grip;h.grip.position_x=.6f;}
            GodNavigation nav;
            auto step=[&]{++s.sequence;hand_panel_update(s,nav.owner>=0);god_navigation_update(nav,s,{hand_panel_touch_intent(0),hand_panel_touch_intent(1)},{},0,1,.016f);};
            step();s.hands[1].grip_pressed=true;step();CHECK(nav.owner==1&&!hand_panel_touch_intent(1));
            const auto panel=hand_panels()[0];const auto q=panel.pose.q;const auto at=panel.pose.p+ui_rotate(q,UiVec{0,0,.01f}-stock_hand_touch_tip(1));auto& grip=s.hands[1].grip;grip.position_x=at.x;grip.position_y=at.y;grip.position_z=at.z;grip.orientation_x=q.x;grip.orientation_y=q.y;grip.orientation_z=q.z;grip.orientation_w=q.w;
            step();CHECK(hand_panel_touch_intent(1)&&nav.owner<0);CHECK(hand_panels()[0].owner<0);
            grip.position_x=.6f;step();CHECK(!hand_panel_touch_intent(1)&&nav.owner<0);
            s.hands[1].grip_pressed=false;step();s.hands[1].grip_pressed=true;step();CHECK(nav.owner==1);
            for(auto mode:{RightStickMode::Options,RightStickMode::WorldInfo}){
                god_right_stick_mode=mode;god_world_info_hand=1;CHECK(hand_panel_ray_visible(1)&&!hand_panel_ray_visible(0));
                god_world_info_hand=0;CHECK(hand_panel_ray_visible(0)&&!hand_panel_ray_visible(1));
            }
            god_right_stick_mode=RightStickMode::None;
        }
        {
            using namespace ts3vr;
            hand_ui_calibration_edit().active=false;hand_panel_set_modal(false);hand_panel_set_head({0,1.7f,0});
            std::array<UiPanel,4> empty{};hand_panel_publish(empty,{},false);
            for(unsigned id=4;id<hand_panel_count;++id)hand_panel_publish_personal(id,{});
            UiPanel p;p.valid=true;p.pose.p={0,1,-.6f};p.dock=p.pose;p.left=-.3f;p.right=.3f;p.bottom=-.2f;p.top=.2f;
            hand_panel_publish_personal(8,p);
            OpenXRControllerSnapshot s;s.session_focused=s.sample_complete=true;s.reference_space_generation=987;
            for(unsigned h=0;h<2;++h){auto& pose=s.hands[h].grip;pose.action_active=pose.position_tracked=pose.orientation_tracked=pose.position_valid=pose.orientation_valid=true;pose.position_x=h?.295f:-.295f;pose.position_y=1;pose.position_z=-.6f;pose.orientation_x=pose.orientation_w=std::sqrt(.5f);s.hands[h].aim=pose;}
            const auto step=[&](unsigned n=1){for(unsigned i=0;i<n;++i){++s.sequence;hand_panel_update(s,false);}};
            step();for(unsigned h=0;h<2;++h){const auto current=hand_panels()[8];const auto at=current.pose.p+ui_rotate(current.pose.q,{h?.295f:-.295f,0,0});s.hands[h].grip.position_x=at.x;s.hands[h].grip.position_y=at.y;s.hands[h].grip.position_z=at.z;s.hands[h].aim=s.hands[h].grip;}step();s.hands[0].grip_pressed=true;step();s.hands[1].grip_pressed=true;step();
            CHECK(hand_panels()[8].owner==0&&hand_panels()[8].second==1);
            const auto opening=hand_panels()[8];
            // A one-ULP difference in the midpoint after a round trip
            // through world coordinates must still reach a flat sheet.
            {
                UiPanel sheet;sheet.pose.p={0,1,-.6f};sheet.left=-.30f;sheet.right=.30f;
                UiVec a{-.295f,1,-.6f},b{.295f,1,-.6f};
                auto curve=hand_panel_curve_begin(sheet,a,b);
                a.z=b.z=std::nextafter(-.6f,0.f);
                sheet.curvature=.5f;
                for(int f=0;f<900;++f)hand_panel_curve_follow(sheet,curve,a,b,.012f);
                CHECK(sheet.curvature==0);
                CHECK(ui_length(sheet.pose.p-curve.start.pose.p)==0);
                a.z=b.z=-.599f;
                hand_panel_curve_follow(sheet,curve,a,b,1.f);
                CHECK(sheet.curvature>.01f);
            }
            // Translate both held points while simultaneously changing span.
            s.hands[0].grip.position_x+=.01f;s.hands[1].grip.position_x+=.09f;
            for(auto& h:s.hands)h.grip.position_y+=.08f;
            step(700);const auto moved=hand_panels()[8];
            CHECK(moved.scale>opening.scale*1.1f);CHECK(moved.pose.p.y>opening.pose.p.y+.07f);
            s.hands[0].trigger_pressed=true;step();const auto entered=hand_panels()[8];
            CHECK(ui_length(entered.pose.p-moved.pose.p)<.0001f);CHECK(std::abs(entered.scale-moved.scale)<.0001f);
            const UiVec a{ s.hands[0].grip.position_x,s.hands[0].grip.position_y,s.hands[0].grip.position_z};
            const UiVec b{ s.hands[1].grip.position_x,s.hands[1].grip.position_y,s.hands[1].grip.position_z};
            const auto contact=hand_panel_curve_begin(entered,a,b);
            const auto at_curve=[&](float curve){UiPanel target=entered;target.curvature=curve;
                for(unsigned h=0;h<2;++h){const auto at=target.pose.p+ui_rotate(target.pose.q,hand_panel_bend(target,contact.contact[h]*target.scale));
                    s.hands[h].grip.position_x=at.x;s.hands[h].grip.position_y=at.y;s.hands[h].grip.position_z=at.z;}
                step(900);
            };
            const auto attached=[&](float tolerance){const auto& current=hand_panels()[8];for(unsigned h=0;h<2;++h){
                const auto actual=current.pose.p+ui_rotate(current.pose.q,hand_panel_bend(current,contact.contact[h]*current.scale));
                CHECK(ui_length(actual-ui_pose(s.hands[h].grip).p)<tolerance);
            }};
            at_curve(.65f);CHECK(hand_panels()[8].curvature>.5f);attached(.006f);
            CHECK(ui_length(hand_panels()[8].pose.p-entered.pose.p)<.0001f);
            CHECK(std::abs(hand_panels()[8].scale-entered.scale)<.0001f);
            at_curve(1.2f);CHECK(hand_panels()[8].curvature>1.f);attached(.006f);
            at_curve(1.4f);CHECK(std::abs(hand_panels()[8].curvature-1.4f)<.003f);attached(.006f);
            for(auto& h:s.hands)h.grip.position_z+=.10f;
            step(900);const auto clamped=hand_panels()[8];
            CHECK(std::abs(clamped.curvature-1.4f)<.003f);
            CHECK(clamped.pose.p.z>entered.pose.p.z+.08f);attached(.006f);
            // Returning from the max boundary changes shape at the new stable
            // rigid pose; continued travel beyond flat moves the whole sheet.
            const auto start_from_limit=clamped;
            for(unsigned h=0;h<2;++h){auto target=start_from_limit;target.curvature=.5f;
                const auto at=target.pose.p+ui_rotate(target.pose.q,hand_panel_bend(target,contact.contact[h]*target.scale));
                s.hands[h].grip.position_x=at.x;s.hands[h].grip.position_y=at.y;s.hands[h].grip.position_z=at.z;}
            step(900);CHECK(hand_panels()[8].curvature<.7f);attached(.006f);
            CHECK(ui_length(hand_panels()[8].pose.p-start_from_limit.pose.p)<.0001f);
            for(unsigned h=0;h<2;++h){auto target=start_from_limit;target.curvature=0;
                const auto at=target.pose.p+ui_rotate(target.pose.q,hand_panel_bend(target,contact.contact[h]*target.scale));
                s.hands[h].grip.position_x=at.x;s.hands[h].grip.position_y=at.y;s.hands[h].grip.position_z=at.z;}
            step(900);CHECK(hand_panels()[8].curvature==0);attached(.006f);
            const auto flat=hand_panels()[8];for(auto& h:s.hands)h.grip.position_z-=.08f;
            step(900);CHECK(hand_panels()[8].curvature==0);
            CHECK(hand_panels()[8].pose.p.z<flat.pose.p.z-.07f);attached(.006f);
            const auto bent=hand_panels()[8];
            s.hands[1].trigger_pressed=true;step(); // held, not a new press after exit
            s.hands[0].trigger_pressed=false;step();
            CHECK(hand_panels()[8].owner==0&&hand_panels()[8].second==1);
            CHECK(ui_length(hand_panels()[8].pose.p-bent.pose.p)<.0001f);
            const auto after_trigger=hand_panels()[8];
            for(auto& h:s.hands)h.grip.position_y+=.07f;
            step(900);CHECK(hand_panels()[8].pose.p.y>after_trigger.pose.p.y+.06f);
            CHECK(hand_panels()[8].owner==0&&hand_panels()[8].second==1);
            s.hands[1].trigger_pressed=false;step();
            s.hands[1].grip_pressed=false;step();CHECK(hand_panels()[8].owner==0&&hand_panels()[8].second<0);
            s.hands[0].grip_pressed=false;step();CHECK(hand_panels()[8].owner<0&&hand_panel_take_close()==0);
            hand_panel_publish_personal(8,{});
        }
        {
            using namespace ts3vr;
            // At maximum workspace scale a straight, unchanged hand chord is
            // geometrically longer than the maximum-curvature material chord.
            // Respect the physical scale limit, even for that unreachable
            // simultaneous contact target.
            UiPanel p;p.left=-.24f;p.right=.72f;p.scale=2.25f;p.pose.p={0,1,-1};
            UiVec a=p.pose.p+UiVec{p.left*p.scale,0,0},b=p.pose.p+UiVec{p.right*p.scale,0,0};
            auto g=hand_panel_curve_begin(p,a,b);a.z+=.3f;b.z+=.3f;
            hand_panel_curve_follow(p,g,a,b,1);
            CHECK(p.scale<=2.25f);CHECK(p.curvature<=1.4f);
            CHECK(std::isfinite(p.pose.p.x)&&std::isfinite(p.pose.p.y)&&std::isfinite(p.pose.p.z));
            CHECK(std::isfinite(p.pose.q.x)&&std::isfinite(p.pose.q.y)&&std::isfinite(p.pose.q.z)&&std::isfinite(p.pose.q.w));
        }
        {
            using namespace ts3vr;
            // Only detached player-space presentation rebases. Position and
            // orientation come from the actual old/new HMD LOCAL poses.
            const UiPose old_head{{.7f,1.6f,-.2f},ui_euler(0,34,0)};
            const UiPose new_head{{-.1f,1.7f,.1f},ui_euler(0,-27,0)};
            OpenXRControllerSnapshot s{};s.sample_complete=s.session_focused=true;
            s.reference_space_generation=1400;s.sequence=1;
            hand_panel_set_head(old_head.p,old_head.q);hand_panel_update(s);
            std::array<UiPose,3> before{},relative{};std::array<float,3> scales{},curves{};
            for(unsigned n=0;n<3;++n){auto& p=const_cast<UiPanel&>(hand_panels()[n?7+n:4]);
                p.valid=p.detached=true;p.owner=p.second=-1;
                p.pose=ui_compose(old_head,{{-.5f+n*.43f,-.12f+n*.10f,-.65f},ui_euler(6+n*3,12+n*8,0)});
                p.scale=1.1f+n*.2f;p.curvature=n*.35f;p.placing=n==1;
                if(p.placing)p.placement=p.pose;
                before[n]=p.pose;relative[n]=ui_relative(old_head,p.pose);scales[n]=p.scale;curves[n]=p.curvature;
            }
            hand_panel_set_head(new_head.p,new_head.q);s.reference_space_generation++;s.sequence++;
            hand_panel_update(s);
            for(unsigned n=0;n<3;++n){const auto& p=hand_panels()[n?7+n:4];const auto expected=ui_compose(new_head,relative[n]);
                CHECK(ui_length(p.pose.p-expected.p)<.00001f);
                CHECK(ui_length(ui_rotate(p.pose.q,{0,0,1})-ui_rotate(expected.q,{0,0,1}))<.00001f);
                CHECK(p.scale==scales[n]&&p.curvature==curves[n]&&p.detached);
                if(n==1)CHECK(ui_length(p.placement.p-expected.p)<.00001f);
            }
            const auto& first=hand_panels()[4];const auto& second=hand_panels()[8];
            CHECK(std::abs(ui_length(first.pose.p-second.pose.p)-ui_length(before[0].p-before[1].p))<.00001f);
        }
        {
            using namespace ts3vr;
            // Dynamic Catalog extents keep the left/bottom anchor, but the
            // visible material must bend symmetrically about its own midpoint.
            UiPanel p;p.left=-.25f;p.right=.85f;p.bottom=-.2f;p.top=.3f;p.scale=1.3f;p.curvature=1.2f;
            const float center=hand_panel_curve_center(p);
            const auto l=hand_panel_bend(p,{p.left*p.scale,0,0});
            const auto r=hand_panel_bend(p,{p.right*p.scale,0,0});
            CHECK(std::abs(l.z-r.z)<.000001f);CHECK(std::abs(l.x+r.x-2*center)<.000001f);
            for(float x=p.left*p.scale;x<=p.right*p.scale;x+=.013f){
                const UiVec v{x,.08f,0};CHECK(ui_length(hand_panel_unbend(p,hand_panel_bend(p,v))-v)<.00001f);
            }
            // Curvature release resumes the real material pair, including when
            // fixed-scale bending left a chord mismatch with the physical hands.
            p.pose.p={0,1.1f,-.6f};p.curvature=0;
            UiVec a=p.pose.p+UiVec{p.left*p.scale,.1f,0},b=p.pose.p+UiVec{p.right*p.scale,.1f,0};
            auto g=hand_panel_curve_begin(p,a,b);a.z+=.12f;b.z+=.12f;
            for(int n=0;n<100;++n)hand_panel_curve_follow(p,g,a,b,.2f);
            const auto before=p;const auto two=hand_panel_two_resume(p,g,{},{});
            CHECK(ui_length(two.contact[0]-g.contact[0])<.00001f);
            CHECK(ui_length(two.contact[1]-g.contact[1])<.00001f);
            CHECK(ui_length(p.pose.p-before.pose.p)==0&&p.scale==before.scale);
            for(int n=0;n<100;++n)hand_panel_two_follow(p,two,a,b,{},{},.2f,.2f);
            for(unsigned h=0;h<2;++h){const auto actual=p.pose.p+ui_rotate(p.pose.q,hand_panel_bend(p,g.contact[h]*p.scale));
                CHECK(ui_length(actual-(h?b:a))<.003f);}
        }
        {
            using namespace ts3vr;
            UiPanel p;p.left=-.25f;p.right=.75f;p.scale=1;p.pose.p={0,1,-.7f};
            const UiVec a0=p.pose.p+UiVec{p.left,0,0},b0=p.pose.p+UiVec{p.right,0,0};
            auto g=hand_panel_curve_begin(p,a0,b0);float last_velocity=0,max_step=0,max_accel=0,max_scale_step=0;
            bool hit_max=false,hit_flat=false;
            for(int frame=0;frame<1600;++frame){
                const float depth=frame<700?frame*.0005f:.35f-(frame-700)*.0005f;
                const auto before=p;hand_panel_curve_follow(p,g,a0+UiVec{0,0,depth},b0+UiVec{0,0,depth},.15f);
                const float velocity=p.pose.p.z-before.pose.p.z;
                max_step=std::max(max_step,ui_length(p.pose.p-before.pose.p));max_accel=std::max(max_accel,std::abs(velocity-last_velocity));
                max_scale_step=std::max(max_scale_step,std::abs(p.scale-before.scale));last_velocity=velocity;
                hit_max|=p.curvature>=1.399f;hit_flat|=frame>800&&p.curvature==0;
                CHECK(p.curvature>=0&&p.curvature<=1.4f);
            }
            std::cout<<"dense clamp max_pose_step="<<max_step<<" max_velocity_delta="<<max_accel<<" max_scale_step="<<max_scale_step<<'\n';
            CHECK(hit_max&&hit_flat);CHECK(max_step<.004f);CHECK(max_accel<.002f);CHECK(max_scale_step<.02f);
        }
        {
            using namespace ts3vr;
            UiPanel p;p.left=-.6f;p.right=.6f;p.scale=1.3f;p.curvature=1.1f;
            p.pose={{.2f,1.2f,-.8f},ui_euler(8,31,0)};
            const auto pose=p.pose;hand_panel_retain_curve_basis(p);
            const UiVec material{-.3f,.1f,0};
            const auto point=hand_panel_bend(p,material);const float angle=hand_panel_curve_angle(p,material.x);
            p.right=1.1f;p.top=.8f;
            CHECK(ui_length(hand_panel_bend(p,material)-point)<.000001f);
            CHECK(std::abs(hand_panel_curve_angle(p,material.x)-angle)<.000001f);
            CHECK(ui_length(hand_panel_unbend(p,point)-material)<.00001f);
            CHECK(ui_length(p.pose.p-pose.p)==0&&p.pose.q.w==pose.q.w);
            p.right=.35f;CHECK(ui_length(hand_panel_bend(p,material)-point)<.000001f);
        }
        {
            using namespace ts3vr;
            UiPose aim{{.1f,1.2f,-.3f},{}};OpenXREyeRenderView view;view.width=1280;view.height=1400;
            WorldRayFrame f{aim,view,2,99,7,42,1};
            // Stock copied the image before Present advanced from99 to100.
            // Color identity, eye projection, hand and reference still match.
            CHECK(world_ray_publication_matches(f,42,7,1,view,aim));
            CHECK(!world_ray_publication_matches(f,43,7,1,view,aim));
            CHECK(!world_ray_publication_matches(f,42,8,1,view,aim));
            CHECK(!world_ray_publication_matches(f,42,7,0,view,aim));
            auto moved=view;moved.position_x+=.01f;
            CHECK(!world_ray_publication_matches(f,42,7,1,moved,aim));
            auto hand=aim;hand.q=ui_euler(0,20,0);
            CHECK(!world_ray_publication_matches(f,42,7,1,view,hand));
            f.color_generation=0;CHECK(!world_ray_publication_matches(f,0,7,1,view,aim));
        }
        {
            using namespace ts3vr;
            // A passive cross-hand UI hover must not starve the operative
            // World press of current GPU requests. Exercise actual pointers,
            // release/focus/tracking guards, rather than mock selection flags.
            hand_ui_calibration_edit().active=false;hand_panel_set_modal(false);
            god_right_stick_mode=RightStickMode::None;god_world_info_hand=1;
            std::array<UiPanel,4> empty{};hand_panel_publish(empty,{},false);
            // Previous tests deliberately detach hand panels. Empty publication
            // preserves those user panels; reset only this test's fixture.
            for(unsigned id=0;id<4;++id)const_cast<UiPanel&>(hand_panels()[id])={};
            for(unsigned id=4;id<hand_panel_count;++id)hand_panel_publish_personal(id,{});
            UiPanel p;p.valid=true;p.pose.p={0,1,-.6f};p.dock=p.pose;
            hand_panel_publish_personal(10,p);
            OpenXRControllerSnapshot s;s.session_focused=s.sample_complete=true;
            s.reference_space_generation=1401;s.sequence=100000;
            for(unsigned h=0;h<2;++h){auto& hand=s.hands[h];hand.active=hand.trigger_active=true;
                auto& pose=hand.grip;pose.action_active=pose.position_tracked=pose.orientation_tracked=pose.position_valid=pose.orientation_valid=true;
                pose.position_x=h?1.f:0.f;pose.position_y=1;hand.aim=pose;}
            const auto step=[&]{++s.sequence;hand_panel_update(s,false);};
            Sleep(190);step();
            // Only the explicitly selected ray can see distant panel 10.
            CHECK(hand_panel_pointers()[0].panel_id<0 && hand_panel_pointers()[1].panel_id<0);
            CHECK(!hand_panel_blocks_input(1));
            CHECK(hand_panel_ray_hand()==1);
            s.hands[0].trigger_pressed=true;step();
            CHECK(hand_panel_ray_hand()==0 && hand_panel_pointers()[0].panel_id==10);
            s.hands[0].trigger_pressed=false;step();
            s.hands[1].trigger_pressed=true;step();CHECK(hand_panel_ray_hand()==1);
            CHECK(hand_panel_pointers()[0].panel_id<0);
            s.hands[1].aim.position_tracked=false;step();CHECK(!hand_panel_ray_visible(1));
            s.hands[1].aim.position_tracked=true;step();CHECK(hand_panel_ray_hand()==1);
            s.hands[1].trigger_pressed=false;step();CHECK(hand_panel_ray_hand()==1);
            s.hands[1].trigger_pressed=true;step();CHECK(hand_panel_ray_hand()==1);
            s.session_focused=false;step();CHECK(hand_panel_blocks_input(1));
            s.session_focused=true;step();CHECK(hand_panel_ray_hand()==1);
            s.hands[1].trigger_pressed=false;step();
            UiPanel closing;closing.valid=closing.placing=true;
            closing.pose.p={2,1,-.6f};closing.placement.p={2.1f,1,-.6f};closing.dock=closing.pose;
            hand_panel_publish_personal(11,closing);step();CHECK(hand_panel_blocks_input(1));
            hand_panel_publish_personal(11,{});step();
            CHECK(!hand_panels()[11].valid&&hand_panels()[11].placing);
            Sleep(190);step();CHECK(!hand_panel_blocks_input(1));
            s.hands[1].trigger_pressed=true;step();CHECK(hand_panel_ray_hand()==1);
            s.hands[1].trigger_pressed=false;step();

            hand_panel_reset_editor_workspace(HandPanelScope::Town);
            std::array<UiPanel,4> editor_docks{};
            editor_docks[0]=p;
            editor_docks[0].hand=0;
            editor_docks[0].valid=true;
            auto& empty_side=const_cast<UiPanel&>(hand_panels()[3]);
            empty_side.detached=empty_side.valid=true;
            empty_side.owner=0;
            hand_panel_publish(editor_docks,{{0,0x53AFAD25,0,0,.04f,.04f}},false,true);
            CHECK(!hand_panels()[0].detached&&hand_panels()[0].hand==0);
            CHECK(!empty_side.input_enabled && !empty_side.valid && empty_side.owner<0);
            empty_side={};
            UiPanel editor=p;
            editor.pose.p.x=1;
            editor.dock=editor.pose;
            hand_panel_publish_personal(hand_panel_editor_first,editor);
            const auto editor_step=[&]{++s.sequence;hand_panel_update(s,false,HandPanelScope::Town);};
            editor_step();
            CHECK(hand_panel_pointers()[0].panel_id<0);
            CHECK(!hand_panel_guards_world(0));
            CHECK(hand_panel_pointers()[1].panel_id==hand_panel_editor_first);

            UiPanel modal=editor;
            modal.pose.p.z=-.8f; // Ownership, not proximity, must win.
            modal.dock=modal.pose;
            hand_panel_publish_personal(hand_panel_editor_modal,modal);
            hand_panel_set_modal(true);
            editor_step();
            CHECK(hand_panel_pointers()[1].panel_id==hand_panel_editor_modal);

            hand_panel_set_modal(false);
            hand_panel_reset_editor_workspace(HandPanelScope::Gameplay);
            hand_panel_publish({}, {}, false);
            step();
            CHECK(hand_panel_ray_hand()==1);
            CHECK(hand_panel_pointers()[0].panel_id<0 && hand_panel_pointers()[1].panel_id<0);
            s.hands[0].trigger_pressed=true;step();
            CHECK(hand_panel_pointers()[0].panel_id==10);
            CHECK(hand_panel_pointers()[1].panel_id<0);
            s.hands[0].trigger_pressed=false;step();
            CHECK(!hand_panels()[10].pinned);
            hand_panel_publish_personal(10,{});
            UiPanel actions=p;actions.left=-.014f;actions.right=.20f;
            actions.top=.014f;actions.bottom=-.08f;
            hand_panel_publish_personal(hand_panel_queue,actions);
            CHECK(!hand_panels()[hand_panel_queue].pinned);
            hand_panel_publish_personal(hand_panel_queue,{});
            {
                UiPose head{};head.p={0,1.7f,0};
                UiPanel keys{},bar{};
                keys.valid=bar.valid=true;
                keys.pose={{0,1.123f,-.58f},ui_euler(-32,0,0)};
                bar.pose={{0,1.15f,-.59f},ui_euler(-31,0,0)};
                const auto initial=keys.pose.p;
                CHECK(!hand_panel_clear_locked_footer(keys,bar,head));
                bar.pinned=true;
                CHECK(hand_panel_clear_locked_footer(keys,bar,head));
                CHECK(std::abs(ui_length(initial-head.p)-ui_length(keys.pose.p-head.p))<.00001f);
                CHECK(keys.pose.p.y<initial.y && !hand_panel_clear_locked_footer(keys,bar,head));
        // A stored keyboard to the side needs no correction. A smaller
        // keyboard in the centre must clear the locked bar on reopen.
        keys.pose.p=initial;keys.pose.p.x+=.60f;
        CHECK(!hand_panel_clear_locked_footer(keys,bar,head));
        keys.pose.p=initial;keys.scale=.65f;keys.pinned=true;
        CHECK(!hand_panel_clear_locked_footer(keys,bar,head));
        keys.pinned=false;
        CHECK(hand_panel_clear_locked_footer(keys,bar,head));
        CHECK(!hand_panel_clear_locked_footer(keys,bar,head));
        CHECK(keys.scale==.65f && std::abs(ui_length(initial-head.p)-ui_length(keys.pose.p-head.p))<.00001f);
            }
            // Sample the exact trigger threshold at multiple controller rates.
            using Result=PanelLatch::Action;
            for(unsigned ms:{7u,11u,32u,90u,120u}){
                PanelLatch latch;
                for(unsigned t=0;t<1200;t+=ms)
                    CHECK(latch.update(t,false,true,t==0,0)==Result::None);
                CHECK(latch.update(1200,false,true,false,0)==Result::Toggle);
                CHECK(latch.update(1220,true,true,false,.2f)==Result::None);
                CHECK(latch.update(1230,true,false,false,.2f)==Result::None);
                latch={};
                for(unsigned t=0;t<=1700;t+=ms)
                    CHECK(latch.update(t,true,false,false,.00013f*t)==Result::None);
                latch={};
                CHECK(latch.update(0,true,false,false,0)==Result::None);
                CHECK(latch.update(30,true,false,false,.03f)==Result::None);
                CHECK(latch.update(110,true,false,false,.104f)==Result::Pull);
                latch={};
                CHECK(latch.update(0,true,true,true,0)==Result::None);
                CHECK(latch.update(1990,true,true,false,.14f)==Result::None);
                CHECK(latch.update(2000,true,false,false,.14f)==Result::None);
            }
            {
                PanelLatch paused;
                for(uint64_t t=0;t<=600;t+=100)
                    CHECK(paused.update(t,false,true,t==0,0)==Result::None);
                CHECK(paused.update(1141,false,true,false,0)==Result::None);
                CHECK(std::abs(paused.progress-.5f)<.001f);
                for(uint64_t t=1241;t<=1641;t+=100)
                    CHECK(paused.update(t,false,true,false,0)==Result::None);
                CHECK(paused.update(1741,false,true,false,0)==Result::Toggle);
                PanelLatch interrupted;
                CHECK(interrupted.update(0,true,false,false,0)==Result::None);
                CHECK(interrupted.update(541,true,false,false,.15f)==Result::None);
            }
            actions.top=.05f;
            hand_panel_publish_personal(4,actions,true);
            const auto& tray=hand_panels()[4];
            auto& first=s.hands[0];
            const auto away=first.grip;
            first.grip.position_x=.09f;first.grip.position_y=1+tray.bottom;
            first.grip.position_z=-.6f;first.aim=first.grip;step();
            first.grip_pressed=true;step();
            CHECK(tray.owner==0);
            first.trigger_pressed=true;step();Sleep(32);step();
            CHECK(!tray.pinned && hand_panel_latch_progress(4)>0);
            first.trigger_pressed=false;step();
            CHECK(!tray.pinned && hand_panel_latch_progress(4)==0 && !tray.unlocked_at);
            CHECK(hand_panel_rim_rgb(0)==0xffffffu && hand_panel_rim_rgb(1)==0xffd05au);
            first.trigger_pressed=true;step();
            for(unsigned t=0;t<13;++t){Sleep(100);step();}
            CHECK(tray.pinned && hand_panel_blocks_input(0) && !tray.unlocked_at);
            const auto locked_at=tray.locked_at;
            CHECK(locked_at && hand_panel_lock_pulse(tray,locked_at)==1.f);
            CHECK(hand_panel_lock_pulse(tray,locked_at+60)==1.f);
            CHECK(std::abs(hand_panel_lock_pulse(tray,locked_at+220)-.5f)<.001f);
            CHECK(hand_panel_lock_pulse(tray,locked_at+380)==0.f);
            first.trigger_pressed=false;first.grip_pressed=false;step();
            CHECK(tray.owner<0 && !tray.placing);
            first.grip=away;first.aim=away;step();
            for(auto scope:{HandPanelScope::Town,HandPanelScope::Cas,HandPanelScope::Entry,HandPanelScope::Gameplay}){
                hand_panel_reset_editor_workspace(scope);
                ++s.sequence;hand_panel_update(s,false,scope);
                CHECK(!hand_panels()[hand_panel_queue].valid && tray.pinned && tray.owner<0);
            }
            actions.pose.p.x+=.1f;
            hand_panel_publish_personal(4,actions,true);
            step();
            CHECK(tray.valid && tray.pinned && std::abs(tray.pose.p.x)<.001f);
            first.aim.position_x=.09f;first.aim.position_y=1+tray.bottom;
            first.aim.position_z=-.12f;step();
            UiVec contact{};
            CHECK(hand_panel_border_contact(4,0,contact));
            first.trigger_pressed=true;step();CHECK(tray.owner<0 && tray.pinned);
            first.trigger_pressed=false;step();
            first.grip=first.aim;first.grip.position_z=-.6f;step();
            first.grip_pressed=true;step();CHECK(tray.owner==0 && tray.pinned);
            const auto fixed=tray.pose.p;
            first.grip.position_z+=.032f;Sleep(20);step();
            CHECK(tray.pinned && ui_length(tray.pose.p-fixed)<1e-6f);
            first.grip.position_z+=.09f;Sleep(20);step();
            CHECK(!tray.pinned && tray.owner==0 && ui_length(tray.pose.p-fixed)<1e-6f);
            first.grip_pressed=false;step();
            CHECK(!tray.placing && !tray.docking && ui_length(tray.pose.p-fixed)<1e-6f);
            const auto pulse=[&](){
                const uint64_t at=tray.unlocked_at;
                CHECK(at && hand_panel_unlock_pulse(tray,at-1)==0);
                CHECK(hand_panel_unlock_pulse(tray,at)==1 && hand_panel_unlock_pulse(tray,at+60)==1);
                CHECK(std::abs(hand_panel_unlock_pulse(tray,at+220)-.5f)<.001f);
                CHECK(hand_panel_unlock_pulse(tray,at+380)==0);
            };
            pulse(); // Pulled free, fingers already open.
            first.grip.position_z=-.6f;step();
            for(unsigned pass=0;pass<2;++pass){
                first.grip_pressed=true;step();CHECK(tray.owner==0);
                first.trigger_pressed=true;step();
                for(unsigned t=0;t<13;++t){Sleep(100);step();}
                CHECK(tray.pinned==(pass==0));
        CHECK(hand_panel_physical_grip(0) && !hand_panel_ray_visible(0));
        if(pass==1){
            auto from=tray.pose.p;
            first.grip.position_z+=.06f;
            for(unsigned j=0;j<12;++j){ Sleep(20);step(); }
            CHECK(std::abs(tray.pose.p.z-from.z-.06f)<.005f);
        }
                if(pass==0)CHECK(!tray.unlocked_at);else pulse();
                first.trigger_pressed=false;first.grip_pressed=false;step();
            }
            pulse();
            hand_panel_publish_personal(4,{});
            CHECK(!tray.unlocked_at);
            // Do not hand an in-progress grip and its Trigger timer to a
            // different Stock window reusing this surface without an empty frame.
            actions.stock_owner=107;
            hand_panel_publish_personal(4,actions,true);
            first.grip_pressed=true;step();CHECK(tray.owner==0);
            first.trigger_pressed=true;step();Sleep(32);step();
            CHECK(hand_panel_latch_progress(4)>0);
            actions.top+=.01f;
            hand_panel_publish_personal(4,actions,true);step();
            CHECK(tray.owner==0 && hand_panel_latch_progress(4)>0);
            actions.stock_owner=108;
            hand_panel_publish_personal(4,actions,true);step();
            CHECK(tray.valid && tray.stock_owner==108 && tray.owner<0 && tray.second<0);
            CHECK(!tray.pinned && !tray.unlocked_at && hand_panel_latch_progress(4)==0);
            first.trigger_pressed=false;step();
            CHECK(tray.owner<0);
            first.grip_pressed=false;step();
            first.grip_pressed=true;step();CHECK(tray.owner==0);
            auto& partner=s.hands[1];
            const auto prior_partner=partner;
            partner.grip=partner.aim=first.grip;
            partner.grip.position_x=partner.aim.position_x=.20f;
            partner.grip_pressed=true;step();
            CHECK(tray.owner==0 && tray.second==1);
            partner.grip_pressed=false;step();
            CHECK(tray.owner==0 && tray.second<0);
            const auto after_pair=tray.pose.p;
            first.grip.position_y+=.008f;Sleep(20);step();
            CHECK(ui_length(tray.pose.p-after_pair)<1e-6f);
            first.grip.position_y-=.008f;
            partner.grip_pressed=true;step();
            CHECK(tray.owner==0 && tray.second==1);
            first.grip_pressed=false;step();
            CHECK(tray.owner==1 && tray.second<0);
            const auto after_transfer=tray.pose.p;
            partner.grip.position_y+=.008f;Sleep(20);step();
            CHECK(ui_length(tray.pose.p-after_transfer)<1e-6f);
            partner=prior_partner;step();
            hand_panel_publish_personal(4,{});
            // Only the fresh press chooses the bending hand. An old single
            // grip Trigger must not keep bending after the new one opens.
            actions.left=-.38f;actions.right=.38f;
            hand_panel_publish_personal(5,actions,true);
            const auto& wide=hand_panels()[5];
            const auto touch_edge=[&](auto& h,float x){
                const auto point=wide.pose.p+ui_rotate(wide.pose.q,{x*wide.scale,0,0});
                h.grip.position_x=point.x;h.grip.position_y=point.y;h.grip.position_z=point.z;
                h.aim=h.grip;
            };
            touch_edge(first,actions.left);touch_edge(partner,actions.right);step();
            first.grip_pressed=true;step();CHECK(wide.owner==0);
            first.trigger_pressed=true;step();
            partner.grip_pressed=true;step();CHECK(wide.second==1);
            partner.trigger_pressed=true;step();
            first.grip.position_z+=.036f;partner.grip.position_z+=.036f;
            Sleep(25);step();CHECK(wide.curvature>.01f);
            partner.trigger_pressed=false;step();
            const auto after_bend=wide.curvature;
            first.grip.position_z+=.04f;partner.grip.position_z+=.04f;
            Sleep(25);step();
            CHECK(std::abs(wide.curvature-after_bend)<1e-6f);
            CHECK(!wide.pinned && hand_panel_latch_progress(5)==0.f);
            first.grip_pressed=first.trigger_pressed=partner.grip_pressed=false;step();
            partner=prior_partner;
            hand_panel_publish_personal(5,{});
            // A confirmed lock/unlock must survive a workspace change
            // before the controllers return to neutral, isolated from CAS.
            const auto bar_id=hand_panel_editor_first;
            hand_panel_reset_editor_workspace(HandPanelScope::Town);
            hand_panel_publish_personal(bar_id,actions);
            const auto& bar=hand_panels()[bar_id];
            first.grip.position_x=bar.pose.p.x;
            first.grip.position_y=bar.pose.p.y+bar.bottom*bar.scale;
            first.grip.position_z=bar.pose.p.z;
            first.aim=first.grip;editor_step();
            const auto original_bar=bar.pose;
            for(int pass=0;pass<2;++pass){
                first.grip_pressed=true;editor_step();CHECK(bar.owner==0);
                first.trigger_pressed=true;editor_step();
                for(int n=0;n<13;++n){Sleep(100);editor_step();}
                CHECK(bar.pinned==(pass==0));
                hand_panel_reset_editor_workspace(HandPanelScope::Cas);
                hand_panel_publish_personal(bar_id,actions);
                ++s.sequence;hand_panel_update(s,false,HandPanelScope::Cas);
                CHECK(!bar.pinned && bar.owner<0);
                first.trigger_pressed=first.grip_pressed=false;
                ++s.sequence;hand_panel_update(s,false,HandPanelScope::Cas);
                hand_panel_reset_editor_workspace(HandPanelScope::Town);
                hand_panel_publish_personal(bar_id,actions);
                editor_step();
                CHECK(bar.valid && bar.owner<0 && bar.pinned==(pass==0));
                CHECK(ui_length(bar.pose.p-original_bar.p)<1e-5f && !bar.unlocked_at);
            }
            hand_panel_reset_editor_workspace(HandPanelScope::Gameplay);
            step();
        }
        {
            struct FloatDevice {
                std::array<float,1024> v{};std::array<float,896> p{};
                HRESULT get=S_OK,setV=S_OK,setP=S_OK;int writes=0;
                HRESULT GetVertexShaderConstantF(UINT first,float* out,UINT count){CHECK(first==0&&count==256);std::copy(v.begin(),v.end(),out);return get;}
                HRESULT GetPixelShaderConstantF(UINT first,float* out,UINT count){CHECK(first==0&&count==224);std::copy(p.begin(),p.end(),out);return get;}
                HRESULT SetVertexShaderConstantF(UINT first,const float* in,UINT count){CHECK(first==0&&count==256);++writes;std::copy_n(in,1024,v.begin());return setV;}
                HRESULT SetPixelShaderConstantF(UINT first,const float* in,UINT count){CHECK(first==0&&count==224);++writes;std::copy_n(in,896,p.begin());return setP;}
            } d;
            for(unsigned i=0;i<d.v.size();++i)d.v[i]=float(i)+.25f;
            for(unsigned i=0;i<d.p.size();++i)d.p[i]=float(i)-.5f;
            const auto v=d.v;const auto p=d.p;
            ts3vr::ScopedEyeShaderFloats<FloatDevice> saved(&d);CHECK(saved.valid());
            d.v.fill(0);d.p.fill(0);CHECK(saved.restore()==S_OK&&d.v==v&&d.p==p&&d.writes==2);
            CHECK(saved.restore()==S_FALSE&&d.writes==2);
            d.get=E_FAIL;ts3vr::ScopedEyeShaderFloats<FloatDevice> failed(&d);CHECK(!failed.valid()&&failed.restore()==S_FALSE&&d.writes==2);
            d.get=S_OK;d.setV=D3DERR_DEVICELOST;ts3vr::ScopedEyeShaderFloats<FloatDevice> lost(&d);CHECK(lost.restore()==D3DERR_DEVICELOST&&d.writes==4);
            ts3vr::ScopedEyeShaderFloats<FloatDevice> empty(nullptr);CHECK(!empty.valid());
        }
        {
            ts3vr::AudioCameraSourceFields source{};
            source.transform={1,0,0,0,0,1,0,0,0,0,1,0,0,0,0,1};
            source.target={0,0,-10,1};source.lod_interest={1,2,-3,1};source.stored_distance=10;source.use_lod_interest=source.use_target_distance=1;
            const auto saved=source;
            const float center[16]{0,0,-1,0,0,1,0,0,1,0,0,0,100,20,300,1};
            ts3vr::AudioCameraContext context{};CHECK(ts3vr::make_audio_camera_context(source,center,context));
            CHECK(!std::memcmp(&source,&saved,sizeof(source)));
            float position[4]{},target[4]{},interest[4]{},view[16]{};
            std::memcpy(position,context.bytes.data()+0x60,16);std::memcpy(target,context.bytes.data()+0x200,16);
            std::memcpy(interest,context.bytes.data()+0x240,16);std::memcpy(view,context.bytes.data()+0xb0,64);
            CHECK(position[0]==100&&position[1]==20&&position[2]==300&&position[3]==1);
            CHECK(target[0]==90&&target[1]==20&&target[2]==300&&target[3]==1);
            CHECK(interest[0]==97&&interest[1]==22&&interest[2]==299&&interest[3]==1);
            CHECK(view[12]==300&&view[13]==-20&&view[14]==-100&&view[15]==1);
            for(unsigned k=0;k<3;++k){float local=view[12+k];for(unsigned j=0;j<3;++j)local+=target[j]*view[j*4+k];CHECK(local==(k==2?-10.f:0.f));}
            CHECK(context.bytes[0x6dd]==1&&context.bytes[0x6e0]==1);
            auto invalid=source;invalid.transform[0]=2;const auto unchanged=context;
            CHECK(!ts3vr::make_audio_camera_context(invalid,center,context)&&context.bytes==unchanged.bytes);
            invalid=source;invalid.transform[0]=-1;CHECK(!ts3vr::make_audio_camera_context(invalid,center,context));
            invalid=source;invalid.stored_distance=std::numeric_limits<float>::quiet_NaN();CHECK(!ts3vr::make_audio_camera_context(invalid,center,context));
            const float vertical[16]{1,0,0,0,0,0,-1,0,0,1,0,0,100,20,300,1};
            CHECK(ts3vr::audio_rigid_camera(vertical)&&!ts3vr::make_audio_camera_context(source,vertical,context));
            CHECK(!ts3vr::read_audio_camera_source(nullptr,source));
            ts3vr::AudioCameraPublication publication;ts3vr::AudioCameraContext readback{};
            CHECK(!publication.read(1,2,100,readback));CHECK(publication.publish(1,2,100,context));
            CHECK(publication.read(1,2,100,readback)&&readback.bytes==context.bytes);
            CHECK(!publication.read(2,2,100,readback)&&!publication.read(1,3,100,readback));
            CHECK(!publication.read(1,2,99,readback)&&!publication.read(1,2,351,readback));
            {ts3vr::AudioCameraFrameScope failed{&publication};}CHECK(!publication.read(1,2,101,readback));
            CHECK(publication.publish(1,2,200,context));{ts3vr::AudioCameraFrameScope completed{&publication,true};}
            CHECK(publication.read(1,2,201,readback));publication.invalidate();CHECK(!publication.read(1,2,201,readback));
            CHECK(!publication.publish(0,2,300,context));
            uint64_t publication_tick=777;CHECK(publication.publish(1,2,400,context));
            CHECK(publication.read(1,2,600,readback,&publication_tick)&&publication_tick==400);
            publication_tick=777;CHECK(!publication.read(1,2,651,readback,&publication_tick)&&publication_tick==777);
            ts3vr::AudioListenerOriginReceipt receipt;std::array<float,3> origin{7,8,9};const auto untouched=origin;
            CHECK(!receipt.consume(true,0,1,2,100,origin)&&origin==untouched);
            receipt.publish(1,2,100,context);
            CHECK(!receipt.consume(false,0,1,2,101,origin)&&origin==untouched);
            CHECK(!receipt.consume(true,1,1,2,101,origin)&&origin==untouched);
            const std::array<float,3> expected_origin{100,20,300};
            CHECK(receipt.consume(true,0,1,2,101,origin)&&origin==expected_origin);
            CHECK(!receipt.consume(true,0,1,2,102,origin));
            for(unsigned failure=0;failure<4;++failure){
                receipt.publish(1,2,100,context);origin=untouched;
                CHECK(!receipt.consume(true,0,failure==0?2:1,failure==1?3:2,failure==2?99:failure==3?351:101,origin)&&origin==untouched);
                CHECK(!receipt.consume(true,0,1,2,101,origin));
            }
            receipt.publish(1,2,200,context);receipt.clear();CHECK(!receipt.consume(true,0,1,2,201,origin));
            receipt.publish(0,2,200,context);CHECK(!receipt.consume(true,0,0,2,201,origin));
            auto invalid_origin=context;const float nan=std::numeric_limits<float>::quiet_NaN();
            std::memcpy(invalid_origin.bytes.data()+0x60,&nan,4);receipt.publish(1,2,200,invalid_origin);
            CHECK(!receipt.consume(true,0,1,2,201,origin));
        }
        {
            std::array<unsigned char,0x40> original{},copy{};
            for(unsigned i=0;i<original.size();++i)original[i]=static_cast<unsigned char>(i);
            original[0x3c]=1;const auto preserved=original;
            CHECK(ts3vr::make_eye_tree_fade_config(original.data(),copy.data()));
            CHECK(original==preserved&&copy[0x3c]==1);
            for(unsigned i=0;i<copy.size();++i)if(i<0x1c||i>=0x2c)CHECK(copy[i]==preserved[i]);
            float coeff[4]{};std::memcpy(coeff,copy.data()+0x1c,sizeof coeff);
            CHECK(coeff[0]==.16f&&coeff[2]==.16f&&coeff[1]==.6f&&coeff[3]==.6f);
            original[0x3c]=0;
            CHECK(ts3vr::make_eye_tree_fade_config(original.data(),copy.data())&&copy==original);
            original=preserved;
            CHECK(!ts3vr::make_eye_tree_fade_config(original.data(),original.data())&&original==preserved);
            CHECK(!ts3vr::make_eye_tree_fade_config(nullptr,copy.data()));
            original[0x3c]=2;copy.fill(0xa5);const auto untouched=copy;
            CHECK(!ts3vr::make_eye_tree_fade_config(original.data(),copy.data())&&copy==untouched);
        }
        {
            struct Block {int applies=0,releases=0;HRESULT result=S_OK;HRESULT Apply(){++applies;return result;}void Release(){++releases;}};
            struct Device {Block* value;HRESULT result=S_OK;HRESULT CreateStateBlock(D3DSTATEBLOCKTYPE type,Block** out){CHECK(type==D3DSBT_ALL);*out=value;return result;}};
            Block a;Device d{&a};
            {ts3vr::ScopedEyeDeviceState<Device,Block> scoped(&d);CHECK(scoped.valid());CHECK(scoped.restore()==S_OK);CHECK(!scoped.valid());CHECK(scoped.restore()==S_FALSE);}
            CHECK(a.applies==1&&a.releases==1);
            Block failed;failed.result=D3DERR_DEVICELOST;d.value=&failed;
            {ts3vr::ScopedEyeDeviceState<Device,Block> scoped(&d);CHECK(scoped.restore()==D3DERR_DEVICELOST);}
            CHECK(failed.applies==1&&failed.releases==1);
            Block partial;d.value=&partial;d.result=E_FAIL;
            {ts3vr::ScopedEyeDeviceState<Device,Block> scoped(&d);CHECK(!scoped.valid());}
            CHECK(partial.applies==0&&partial.releases==1);
            Block abandoned;d.value=&abandoned;d.result=S_OK;
            {ts3vr::ScopedEyeDeviceState<Device,Block> scoped(&d);CHECK(scoped.valid());}
            CHECK(abandoned.applies==0&&abandoned.releases==1);
        }
        {
            alignas(16) std::array<unsigned char,0x6e0> camera{};
            float source[16]{1,0,0,0,0,1,0,0,0,0,1,0,10,20,30,1};
            float destination[16]{0,0,-1,0,0,1,0,0,1,0,0,0,100,200,300,1};
            float point[4]{10,20,13,1};
            for(unsigned i=0;i<3;++i)std::memcpy(camera.data()+0x230+16*i,point,16);
            camera[0x6dd]=camera[0x6de]=1;
            const auto original=camera;
            {
                ts3vr::ScopedCameraInterest scope;CHECK(scope.activate(camera.data(),source,destination));
                float mapped[4]{};std::memcpy(mapped,camera.data()+0x240,16);
                CHECK(std::abs(mapped[0]-83)<.00001f&&mapped[1]==200&&mapped[2]==300&&mapped[3]==1);
                CHECK(std::memcmp(camera.data()+0x230,point,16)==0); // Inactive pending target is exact.
                CHECK(camera[0x6dc]==0&&camera[0x6dd]==1&&camera[0x6de]==1);
                CHECK(!scope.activate(camera.data(),source,source));
                float back[4]{};CHECK(ts3vr::map_camera_interest_point(destination,source,mapped,back));
                for(unsigned i=0;i<4;++i)CHECK(std::abs(back[i]-point[i])<.00001f);
            }
            CHECK(camera==original); // Early scope exit restores all original fields.
            auto invalid=destination; // Explicit invalid destination cannot partially write the camera.
            (void)invalid;destination[0]=std::numeric_limits<float>::quiet_NaN();
            {ts3vr::ScopedCameraInterest scope;CHECK(!scope.activate(camera.data(),source,destination));}
            CHECK(camera==original);
            {ts3vr::ScopedCameraInterest scope;CHECK(!scope.activate(nullptr,source,source));}
        }
        {
            // Observed controller target is 17 units away while SetTransform
            // uses nominal10. Preserve exact target bytes across both Eyes,
            // final source reconstruction, nested scopes and early unwinding.
            alignas(16) std::array<unsigned char,0x6e4> camera{};
            const float actual[4]{1136.0061f,46.8184357f,997.668457f,1};
            const float nominal[4]{1131.75085f,50.8334885f,993.82489f,1};
            std::memcpy(camera.data()+0x200,actual,16);camera[0x6dd]=camera[0x6de]=1;
            const auto original=camera;
            {
                ts3vr::ScopedSourceCameraTarget scope;CHECK(scope.capture(camera.data()));CHECK(!scope.capture(camera.data()));
                std::memcpy(camera.data()+0x200,nominal,16);CHECK(scope.restore());CHECK(camera==original);
                std::memcpy(camera.data()+0x200,nominal,16);CHECK(scope.restore());CHECK(camera==original);
                {
                    ts3vr::ScopedSourceCameraTarget nested;CHECK(nested.capture(camera.data()));
                    std::memset(camera.data()+0x200,0,16);
                }
                CHECK(camera==original);
                std::memcpy(camera.data()+0x200,nominal,16);
            }
            CHECK(camera==original);
            try {ts3vr::ScopedSourceCameraTarget scope;CHECK(scope.capture(camera.data()));std::memset(camera.data()+0x200,0,16);throw 7;}
            catch(int value){CHECK(value==7);}CHECK(camera==original);
            {ts3vr::ScopedSourceCameraTarget scope;CHECK(!scope.capture(nullptr));CHECK(scope.restore());}
            float invalid=std::numeric_limits<float>::infinity();std::memcpy(camera.data()+0x200,&invalid,4);const auto rejected=camera;
            {ts3vr::ScopedSourceCameraTarget scope;CHECK(!scope.capture(camera.data()));}
            CHECK(camera==rejected);
        }
        {
            ts3vr::InitialStockAnchor anchor;
            std::array<float,16> pose{1,0,0,0,0,1,0,0,0,0,1,0,10,20,30,1};
            anchor.observe(pose.data(),0x1234,7,100,1000);
            anchor.observe(pose.data(),0x1234,7,100,1125);
            CHECK(!anchor.ready(pose.data(),0x1234,7,100,1250)); // One frame cannot establish stability.
            anchor.observe(pose.data(),0x1234,7,101,1125);
            anchor.observe(pose.data(),0x1234,7,102,1250);
            CHECK(anchor.ready(pose.data(),0x1234,7,103,1251));
            CHECK(!anchor.ready(pose.data(),0x1234,8,103,1251));
            CHECK(!anchor.ready(pose.data(),0x4321,7,103,1251));
            CHECK(!anchor.ready(pose.data(),0x1234,7,104,1251));
            CHECK(!anchor.ready(pose.data(),0x1234,7,103,1501));
            // Slow drift must accumulate against the baseline, never become
            // "stable" because adjacent frames differ by less than tolerance.
            anchor={};
            for(unsigned i=0;i<20;++i){pose[12]=10+.0003f*i;anchor.observe(pose.data(),0x1234,7,200+i,2000+50*i);}
            CHECK(!anchor.ready(pose.data(),0x1234,7,220,3000));
            pose[12]=std::numeric_limits<float>::quiet_NaN();
            anchor.observe(pose.data(),0x1234,7,221,3001);CHECK(anchor.samples==0);
            pose[12]=10;anchor.observe(pose.data(),0x1234,7,222,3002);
            anchor.observe(pose.data(),0x1234,7,223,4000);CHECK(anchor.samples==1);
            ts3vr::EntryFlightPose flight;
            flight.observe(pose.data(),0x1111,0x1234,8,7,100,1000);
            flight.observe(pose.data(),0x1111,0x1234,8,7,101,1016);
            flight.observe(pose.data(),0x1111,0x1234,8,7,102,1032);
            CHECK(!flight.complete(0x1111,0x1234,8,7,103,1048));
            pose[12]+=2.f;pose[14]-=1.f;
            flight.observe(pose.data(),0x1111,0x1234,8,7,103,1048);
            CHECK(!flight.complete(0x1111,0x1234,9,7,104,1064));
            CHECK(!flight.complete(0x1111,0x1234,8,8,104,1064));
            CHECK(!flight.complete(0x1111,0x1234,8,7,108,1064));
            CHECK(flight.complete(0x1111,0x1234,8,7,104,1064));
            CHECK(flight.last==pose);
            CHECK(flight.complete(0x1111,0x1234,8,7,105,1080));
            CHECK(!flight.complete(0x1111,0x1234,8,7,210,3100));
        }
        {
            ts3vr::TextKeyboardVisibility keyboard;
            keyboard.update(true,100);
            CHECK(keyboard.progress==0.f);
            keyboard.update(true,197);
            const auto midway=ts3vr::hand_panel_transition_ease(keyboard.progress);
            CHECK(midway>.48f&&midway<.52f);
            keyboard.update(false,197);
            CHECK(ts3vr::hand_panel_transition_ease(keyboard.progress)==midway);
            keyboard.update(false,246);
            CHECK(keyboard.progress>0.f&&keyboard.progress<.30f);
            keyboard.update(true,246);
            keyboard.update(true,441);
            CHECK(keyboard.progress==1.f);
            keyboard.update(true,660);
            CHECK(keyboard.progress==1.f);
            keyboard.update(false,660);
            keyboard.update(false,855);
            CHECK(keyboard.progress==0.f);
        }
        std::cout<<"hand UI presentation tests passed\n";
        return 0;
    } catch(const std::exception& e) {std::cerr<<e.what()<<'\n';return 1;}
}
