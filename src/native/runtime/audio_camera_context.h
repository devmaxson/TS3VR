#pragma once
#include <windows.h>
#include <algorithm>
#include <array>
#include <atomic>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <mutex>
#include "scoped_camera_interest.h"

namespace ts3vr {
// Exact86D250 reads only these camera scalars and the two audited getters
// 961400/962140. No Camera methods, vtable, resource or COM ownership is copied.
struct AudioCameraSourceFields {
    std::array<float,16> transform{};
    std::array<float,4> target{},lod_interest{};
    float stored_distance=0;
    unsigned char use_lod_interest=0,use_target_distance=0;
};
struct alignas(16) AudioCameraContext {
    std::array<unsigned char,0x730> bytes{};
};
inline bool read_audio_camera_source(const void* source,AudioCameraSourceFields& fields) noexcept {
    if(!source)return false;
    __try {
        const auto* b=static_cast<const unsigned char*>(source);
        std::memcpy(fields.transform.data(),b+0x30,64);
        std::memcpy(fields.target.data(),b+0x200,16);
        std::memcpy(fields.lod_interest.data(),b+0x240,16);
        std::memcpy(&fields.stored_distance,b+0x270,4);
        fields.use_lod_interest=b[0x6dd];fields.use_target_distance=b[0x6e0];return true;
    }__except(EXCEPTION_EXECUTE_HANDLER){return false;}
}
inline bool audio_rigid_camera(const float* m) noexcept {
    if(!m)return false;
    for(unsigned i=0;i<16;++i)if(!std::isfinite(m[i])||std::fabs(m[i])>1e7f)return false;
    if(std::fabs(m[3])+std::fabs(m[7])+std::fabs(m[11])+std::fabs(m[15]-1)>1e-3f)return false;
    for(unsigned i=0;i<3;++i)for(unsigned j=0;j<3;++j){
        float dot=0;for(unsigned k=0;k<3;++k)dot+=m[i*4+k]*m[j*4+k];
        if(std::fabs(dot-(i==j?1.f:0.f))>1e-3f)return false;
    }
    const float determinant=m[0]*(m[5]*m[10]-m[6]*m[9])-m[1]*(m[4]*m[10]-m[6]*m[8])+m[2]*(m[4]*m[9]-m[5]*m[8]);
    return determinant>.999f&&determinant<1.001f;
}
inline bool make_audio_camera_context(const AudioCameraSourceFields& source,const float* actual_center,AudioCameraContext& output) noexcept {
    if(!audio_rigid_camera(source.transform.data())||!audio_rigid_camera(actual_center)||
       source.use_lod_interest>1||source.use_target_distance>1||
       !std::isfinite(source.stored_distance)||source.stored_distance<0||source.stored_distance>1e6f)return false;
    std::array<float,4> target{},interest{};
    if(!map_camera_interest_point(source.transform.data(),actual_center,source.target.data(),target.data()))return false;
    if(source.use_lod_interest&&!map_camera_interest_point(source.transform.data(),actual_center,source.lod_interest.data(),interest.data()))return false;
    if(!source.use_lod_interest)interest=source.lod_interest;
    std::array<float,16> view{};
    for(unsigned i=0;i<3;++i)for(unsigned j=0;j<3;++j)view[i*4+j]=actual_center[j*4+i];
    for(unsigned j=0;j<3;++j){for(unsigned k=0;k<3;++k)view[12+j]-=actual_center[12+k]*actual_center[j*4+k];}
    view[15]=1;
    // Original86D5FA normalizes (ViewD0.x,0,ViewD0.z) with rsqrt and no
    // zero-vector branch. Keep Stock Audio on its safe original camera at
    // this singularity; never feed that original path a degenerate vector.
    if(view[8]*view[8]+view[10]*view[10]<1e-6f)return false;
    AudioCameraContext made{};
    std::memcpy(made.bytes.data()+0x30,actual_center,64);
    std::memcpy(made.bytes.data()+0xb0,view.data(),64);
    std::memcpy(made.bytes.data()+0x200,target.data(),16);
    std::memcpy(made.bytes.data()+0x240,interest.data(),16);
    std::memcpy(made.bytes.data()+0x270,&source.stored_distance,4);
    made.bytes[0x6dd]=source.use_lod_interest;made.bytes[0x6e0]=source.use_target_distance;
    output=made;return true;
}
// Thread-safe scalar publication, independent of OpenXR/D3D APIs and pointers'
// lifetime. Optional Audio and render callers never wait for each other.
class AudioCameraPublication {
    std::mutex mutex;
    std::atomic<bool> eligible{false};
    uintptr_t source=0;uint64_t generation=0,tick=0;
    AudioCameraContext context{};
public:
    void invalidate() noexcept {eligible.store(false,std::memory_order_release);}
    bool publish(uintptr_t owner,uint64_t reference,uint64_t now,const AudioCameraContext& value) noexcept {
        invalidate();if(!owner)return false;
        std::unique_lock<std::mutex> lock(mutex,std::try_to_lock);if(!lock.owns_lock())return false;
        source=owner;generation=reference;tick=now;context=value;eligible.store(true,std::memory_order_release);return true;
    }
    bool read(uintptr_t owner,uint64_t reference,uint64_t now,AudioCameraContext& value,uint64_t* publication_tick=nullptr) noexcept {
        if(!eligible.load(std::memory_order_acquire))return false;
        std::unique_lock<std::mutex> lock(mutex,std::try_to_lock);
        if(!lock.owns_lock()||!eligible.load(std::memory_order_acquire)||source!=owner||generation!=reference||now<tick||now-tick>250)return false;
        value=context;if(publication_tick)*publication_tick=tick;return true;
    }
};
struct AudioCameraFrameScope {
    AudioCameraPublication* publication=nullptr;bool completed=false;
    ~AudioCameraFrameScope(){if(publication&&!completed)publication->invalidate();}
};
// One Audio86D250 invocation may use the freshly read scalar camera only for
// its exact channel0 submission. Keep the origin from THAT camera so a newer
// render publication cannot pair a new position with the old orientation.
// No native pointer is dereferenced or owned by this receipt.
struct AudioListenerOriginReceipt {
    uintptr_t owner=0;uint64_t generation=0,tick=0;bool valid=false;
    std::array<float,3> origin{};
    void clear() noexcept {valid=false;}
    void publish(uintptr_t source,uint64_t reference,uint64_t now,const AudioCameraContext& context) noexcept {
        clear();std::memcpy(origin.data(),context.bytes.data()+0x60,sizeof(origin));
        if(!source||!std::all_of(origin.begin(),origin.end(),[](float v){return std::isfinite(v)&&std::fabs(v)<1e7f;}))return;
        owner=source;generation=reference;tick=now;valid=true;
    }
    bool consume(bool exact_channel0_call,unsigned channel,uintptr_t source,uint64_t reference,uint64_t now,std::array<float,3>& output) noexcept {
        if(!exact_channel0_call||channel!=0)return false;
        const bool issued=valid;clear();
        if(!issued||source!=owner||reference!=generation||now<tick||now-tick>250)return false;
        output=origin;return true;
    }
};
}
