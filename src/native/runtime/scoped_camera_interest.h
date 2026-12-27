#pragma once
#include <windows.h>
#include <array>
#include <cmath>
#include <cstring>
namespace ts3vr {
inline bool map_camera_interest_point(const float* source,const float* destination,const float* point,float* mapped) noexcept {
    if(!source||!destination||!point||!mapped)return false;
    for(unsigned i=0;i<16;++i)if(!std::isfinite(source[i])||!std::isfinite(destination[i]))return false;
    const float delta[3]{point[0]-source[12],point[1]-source[13],point[2]-source[14]};
    float local[3]{};for(unsigned i=0;i<3;++i)for(unsigned j=0;j<3;++j)local[i]+=delta[j]*source[i*4+j];
    float output[4]{0,0,0,point[3]};
    for(unsigned j=0;j<3;++j){output[j]=destination[12+j];for(unsigned i=0;i<3;++i)output[j]+=local[i]*destination[i*4+j];if(!std::isfinite(output[j]))return false;}
    std::memcpy(mapped,output,sizeof(output));return true;
}
// Camera::SetTransform also overwrites the cached target at +200 from the
// nominal +270 distance. Borrowing the render Camera must preserve the actual
// original target, which can differ from that nominal distance. Pending target,
// explicit interests, matrices and controller state are outside this scope.
class ScopedSourceCameraTarget {
    void* camera=nullptr;std::array<float,4> saved{};
    static bool copy_target(void* value,float* target,bool writing) noexcept {
        __try {auto* bytes=static_cast<unsigned char*>(value)+0x200;
            if(writing)std::memcpy(bytes,target,16);else std::memcpy(target,bytes,16);
            return true;
        }__except(EXCEPTION_EXECUTE_HANDLER){return false;}
    }
public:
    ScopedSourceCameraTarget()=default;
    ScopedSourceCameraTarget(const ScopedSourceCameraTarget&)=delete;
    ScopedSourceCameraTarget& operator=(const ScopedSourceCameraTarget&)=delete;
    ~ScopedSourceCameraTarget(){restore();}
    bool capture(void* value) noexcept {
        if(camera||!value||!copy_target(value,saved.data(),false))return false;
        for(float component:saved)if(!std::isfinite(component))return false;
        camera=value;return true;
    }
    // Reusable after each Eye and again after the final source rebuild.
    bool restore() noexcept {return !camera||copy_target(camera,saved.data(),true);}
};
// Only the three exact Camera interest vectors and their selector flags. No
// resource, scene generation, gameplay-controller or object state is copied.
class ScopedCameraInterest {
    struct State {float point[3][4]{};unsigned char flags[3]{};};
    void* camera=nullptr;State saved{};bool active=false;
    static bool read(void* camera,State& state) noexcept {
        __try {auto* b=static_cast<unsigned char*>(camera);std::memcpy(state.point,b+0x230,sizeof(state.point));std::memcpy(state.flags,b+0x6dc,sizeof(state.flags));return true;}
        __except(EXCEPTION_EXECUTE_HANDLER){return false;}
    }
    static bool write(void* camera,const State& state) noexcept {
        __try {auto* b=static_cast<unsigned char*>(camera);std::memcpy(b+0x230,state.point,sizeof(state.point));std::memcpy(b+0x6dc,state.flags,sizeof(state.flags));return true;}
        __except(EXCEPTION_EXECUTE_HANDLER){return false;}
    }
public:
    ~ScopedCameraInterest(){restore();}
    ScopedCameraInterest()=default;
    ScopedCameraInterest(const ScopedCameraInterest&)=delete;
    ScopedCameraInterest& operator=(const ScopedCameraInterest&)=delete;
    bool activate(void* value,const float* source,const float* destination) noexcept {
        if(active||!value||!read(value,saved))return false;
        State mapped=saved;
        for(unsigned i=0;i<3;++i)if(saved.flags[i]&&!map_camera_interest_point(source,destination,saved.point[i],mapped.point[i]))return false;
        camera=value;active=true;
        if(!write(camera,mapped)){restore();return false;}return true;
    }
    bool restore() noexcept {
        if(!active)return true;
        if(!write(camera,saved))return false;active=false;camera=nullptr;return true;
    }
};
}
