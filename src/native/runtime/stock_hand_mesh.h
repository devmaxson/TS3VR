#pragma once
#include "hand_panel_interaction.h"
#include <filesystem>
#include <fstream>
#include <vector>
#include <array>
#include <cstring>
#include <mutex>
#include "spatial_pie_geometry.h"

namespace ts3vr {
struct StockHandVertex {float x,y,z,nx,ny,nz,u,v;uint32_t bones[4];float weights[4];};
struct StockHandMesh {uint32_t index_tip=0;std::array<UiVec,16> pivots{},axes{};std::vector<StockHandVertex> vertices;std::vector<std::array<uint32_t,3>> triangles;};
struct StockHandContactMesh {std::vector<UiVec> vertices;std::vector<std::array<uint32_t,3>> triangles;uint32_t index_tip=0;uint64_t sequence=~0ull;};
inline std::mutex stock_hand_contact_mutex;
inline std::array<StockHandContactMesh,2> stock_hand_contact_mesh;
inline void stock_hand_publish_contacts(unsigned hand,uint64_t sequence,const std::vector<StockHandVertex>& posed,const StockHandMesh& mesh,UiQuat relative){
    std::lock_guard<std::mutex> lock(stock_hand_contact_mutex);auto& target=stock_hand_contact_mesh[hand];
    if(target.sequence==sequence)return;target.sequence=sequence;
    target.vertices.resize(posed.size());target.triangles=mesh.triangles;target.index_tip=mesh.index_tip;
    for(size_t i=0;i<posed.size();++i)target.vertices[i]=ui_rotate(relative,{posed[i].x,posed[i].y,posed[i].z});
}
inline bool stock_hand_pie_contact(unsigned hand,const UiPose& grip,const SpatialPieInputPlane& plane,UiVec& contact){
    std::lock_guard<std::mutex> lock(stock_hand_contact_mutex);const auto& mesh=stock_hand_contact_mesh[hand];
    const auto inverse=ui_inverse(plane.pose.q),q=ui_mul(inverse,grip.q);
    const auto origin=ui_rotate(inverse,grip.p-plane.pose.p);
    if(ui_length(origin)>.7f)return false;
    std::vector<UiVec> vertices;vertices.reserve(mesh.vertices.size());
    for(auto v:mesh.vertices)vertices.push_back(origin+ui_rotate(q,v));
    bool found=false;float nearest=1e9f;UiVec hit{};
    for(const auto& f:mesh.triangles)if(spatial_pie_triangle_contact(plane,{vertices[f[0]],vertices[f[1]],vertices[f[2]]},hit)){
        // When the actual hand touches multiple options, prefer the contact
        // nearest its visible index fingertip, not a palm/wrist intersection.
        // Only intersected Stock regions participate; this adds no proximity hit.
        const float distance=ui_length(hit-vertices[mesh.index_tip]);if(distance<nearest){nearest=distance;contact=plane.pose.p+ui_rotate(plane.pose.q,hit);found=true;}}
    return found;
}
inline bool stock_hand_mesh_read(const std::filesystem::path& path,std::array<StockHandMesh,2>& target){
    std::ifstream f(path,std::ios::binary);char header[8]{};f.read(header,8);if(std::memcmp(header,"TS3HAND4",8))return false;
    std::array<StockHandMesh,2> next;
    for(auto& mesh:next){uint32_t nv=0,nt=0;f.read(reinterpret_cast<char*>(&nv),4);f.read(reinterpret_cast<char*>(&nt),4);
        f.read(reinterpret_cast<char*>(&mesh.index_tip),4);f.read(reinterpret_cast<char*>(mesh.pivots.data()),sizeof(UiVec)*16);
        f.read(reinterpret_cast<char*>(mesh.axes.data()),sizeof(UiVec)*16);
        if(mesh.index_tip>=nv)return false;
        if(!f||nv<50||nv>2000||nt<50||nt>4000)return false;
        mesh.vertices.resize(nv);mesh.triangles.resize(nt);f.read(reinterpret_cast<char*>(mesh.vertices.data()),nv*sizeof(StockHandVertex));f.read(reinterpret_cast<char*>(mesh.triangles.data()),nt*12);
        if(!f)return false;
        for(const auto& v:mesh.vertices){if(!std::isfinite(v.x)||!std::isfinite(v.y)||!std::isfinite(v.z)||!std::isfinite(v.nx)||!std::isfinite(v.ny)||!std::isfinite(v.nz)||ui_length({v.x,v.y,v.z})>.5f)return false;}
        for(const auto& v:mesh.vertices){float sum=0;for(unsigned j=0;j<4;++j){if(v.bones[j]>=16||!std::isfinite(v.weights[j])||v.weights[j]<0||v.weights[j]>1)return false;sum+=v.weights[j];}if(std::abs(sum-1)>.001f)return false;}
        for(const auto& pivot:mesh.pivots)if(!std::isfinite(pivot.x)||!std::isfinite(pivot.y)||!std::isfinite(pivot.z)||ui_length(pivot)>.5f)return false;
        for(const auto& axis:mesh.axes)if(!std::isfinite(ui_length(axis))||std::abs(ui_length(axis)-1)>.001f)return false;
        for(const auto& triangle:mesh.triangles)for(auto i:triangle)if(i>=nv)return false;
    }
    char extra=0;if(f.read(&extra,1))return false;target=std::move(next);return true;
}

// Native GEOM weights and the installed DeltaBuild0 RIG bind hierarchy.
// Controller curl amplitudes remain VR presentation parameters, not Sims animation state.
inline std::array<UiQuat,16> stock_hand_rotations(const StockHandMesh& mesh,const std::array<float,5>& curls){
    // Curl angles belong to the joint, not to an individual triangle or weight.
    std::array<UiQuat,16> rotations{};
    for(unsigned bone=1;bone<rotations.size();++bone){
        const unsigned finger=(bone-1)/3,segment=(bone-1)%3;
        const float angle=curls[finger]*(segment==0?58.f:68.f)*.00872664626f;
        const auto axis=mesh.axes[bone];
        const float s=std::sin(angle);
        rotations[bone]={axis.x*s,axis.y*s,axis.z*s,std::cos(angle)};
    }
    return rotations;
}
inline StockHandVertex stock_hand_deform(const StockHandMesh& mesh,const StockHandVertex& v,const std::array<UiQuat,16>& rotations){
    UiVec position{},normal{};
    for(unsigned influence=0;influence<4;++influence){const auto bone=v.bones[influence];const float weight=v.weights[influence];if(weight<=0)continue;
        UiVec p{v.x,v.y,v.z},n{v.nx,v.ny,v.nz};
        if(bone){const unsigned finger=(bone-1)/3,segment=(bone-1)%3;
            // Rotate distal-to-proximal around bind-space pivots.
            for(int j=int(segment);j>=0;--j){const auto pivot=mesh.pivots[1+finger*3+unsigned(j)];
                const auto& q=rotations[1+finger*3+unsigned(j)];
                p=pivot+ui_rotate(q,p-pivot);n=ui_rotate(q,n);}}
        position=position+p*weight;normal=normal+n*weight;
    }
    auto result=v;result.x=position.x;result.y=position.y;result.z=position.z;
    const float length=std::max(.001f,ui_length(normal));result.nx=normal.x/length;result.ny=normal.y/length;result.nz=normal.z/length;return result;
}
inline StockHandVertex stock_hand_deform(const StockHandMesh& mesh,const StockHandVertex& v,unsigned,const std::array<float,5>& curls){
    return stock_hand_deform(mesh,v,stock_hand_rotations(mesh,curls));
}
inline std::array<float,5> stock_hand_curl_target(const OpenXRControllerHandState& h){
    const float grip=std::clamp(h.grip_value,0.f,1.f),trigger=std::clamp(h.trigger_value,0.f,1.f);
    return {h.thumb_touched?.24f:.055f,std::max(trigger*1.10f,h.trigger_touched?.10f:.045f),
          .11f+grip*1.00f,.15f+grip*.98f,.19f+grip*.96f};
}
// Derived from the selected native index vertex in the audited GEOM source
// f6107647..., in the same 1.10-scale anatomical frame as the render cache.
inline UiVec stock_hand_neutral_tip(unsigned hand){return {hand==0?-.008203711f:.008203710f,-.14949232f,-.025876040f};}
// Grip supplies palm pronation; Aim supplies the controller's forward pointing
// direction. Do not infer finger extension from Grip +/-Y, which describes the
// grasped tube rather than the platform's pointing direction.
inline UiPose stock_hand_controller_pose(const OpenXRControllerHandState& hand){
    const auto grip=ui_pose(hand.grip);const auto aim=ui_pose(hand.aim);
    UiVec x=ui_rotate(grip.q,{1,0,0}),forward=ui_rotate(aim.q,{0,0,-1});
    const float dot=x.x*forward.x+x.y*forward.y+x.z*forward.z;
    forward=forward-x*dot;const float length=ui_length(forward);
    if(length<.15f||!hand.aim.orientation_tracked)return grip;
    const UiVec y=forward*(-1.f/length),z{x.y*y.z-x.z*y.y,x.z*y.x-x.x*y.z,x.x*y.y-x.y*y.x};
    const float m[3][3]{{x.x,y.x,z.x},{x.y,y.y,z.y},{x.z,y.z,z.z}};
    UiQuat q;const float trace=m[0][0]+m[1][1]+m[2][2];
    if(trace>0){const float s=std::sqrt(trace+1)*2;q={(m[2][1]-m[1][2])/s,(m[0][2]-m[2][0])/s,(m[1][0]-m[0][1])/s,s*.25f};}
    else{unsigned i=m[1][1]>m[0][0]?1:0;if(m[2][2]>m[i][i])i=2;const unsigned j=(i+1)%3,k=(i+2)%3;
        const float s=std::sqrt(1+m[i][i]-m[j][j]-m[k][k])*2;float v[4]{};v[i]=s*.25f;v[j]=(m[j][i]+m[i][j])/s;v[k]=(m[k][i]+m[i][k])/s;v[3]=(m[k][j]-m[j][k])/s;q={v[0],v[1],v[2],v[3]};}
    return {grip.p,q};
}
// The visible hand and its dorsal UI share the same tracking sample and finger axis.
inline UiPose hand_ui_attachment_pose(const OpenXRControllerHandState& hand,unsigned panel) {
    if(panel!=0)return ui_pose(hand.grip);
    const auto model=stock_hand_controller_pose(hand);
    return {model.p,ui_mul(model.q,ui_euler(-90.f,0.f,0.f))};
}
inline UiVec hand_ui_attachment_offset(unsigned hand,unsigned panel,float scale) {
    const bool palm=(panel&1)!=0;
    const float normal=((hand==0)==palm)?1.f:-1.f;
    // Keep the dorsal controls close to the metacarpals at the stock hand's metric scale.
    if(panel==0)return {normal*.032f,0,-.060f};
    return UiVec{normal*.070f,0,-.045f}*scale;
}
constexpr float stock_god_hand_scale=1.10f;
// Render/interaction run on the Present thread. Publish the same skinned
// fingertip used by the visible mesh; no second guessed Touch hand pose.
inline std::array<UiVec,2> stock_hand_visible_tips{{stock_hand_neutral_tip(0),stock_hand_neutral_tip(1)}};
inline UiVec stock_hand_touch_tip(unsigned hand){return stock_hand_visible_tips[hand<2?hand:0];}
inline void stock_hand_publish_tip(unsigned hand,UiVec tip){if(hand<2&&std::isfinite(ui_length(tip))&&ui_length(tip)<.35f)stock_hand_visible_tips[hand]=tip;}

}
