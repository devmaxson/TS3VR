#pragma once
#include <array>
#include <algorithm>
#include <cmath>
#include <cstdint>

namespace ts3vr {
// Initial acquisition only. Samples are the actual original World consumer's
// camera, never an Eye clone or a nominal test environment pose. Until acquisition,
// presentation can continue from the current Stock camera without black frames.
struct InitialStockAnchor {
    std::array<float,16> baseline{};
    uintptr_t camera=0;
    uint64_t generation=0,first_tick=0,last_tick=0,last_frame=0;
    unsigned samples=0;
    static bool finite(const float* matrix) {
        if(!matrix)return false;
        for(unsigned i=0;i<16;++i)if(!std::isfinite(matrix[i]))return false;
        return true;
    }
    bool matches(const float* matrix) const {
        if(!finite(matrix))return false;
        for(unsigned i=0;i<16;++i){
            const float tolerance=i>=12&&i<=14?.0005f:.00001f;
            if(std::fabs(matrix[i]-baseline[i])>tolerance)return false;
        }
        return true;
    }
    void observe(const float* matrix,uintptr_t identity,uint64_t reference,
                 uint64_t frame,uint64_t tick) {
        if(!identity||!finite(matrix)){samples=0;return;}
        if(!samples||camera!=identity||generation!=reference||frame<last_frame||
           tick<last_tick||tick-last_tick>250||!matches(matrix)){
            for(unsigned i=0;i<16;++i)baseline[i]=matrix[i];
            camera=identity;generation=reference;first_tick=last_tick=tick;
            last_frame=frame;samples=1;return;
        }
        if(frame!=last_frame){last_frame=frame;last_tick=tick;if(samples<1024)++samples;}
    }
    bool ready(const float* matrix,uintptr_t identity,uint64_t reference,
               uint64_t frame,uint64_t tick) const {
        return samples>=3&&camera==identity&&generation==reference&&
            frame>=last_frame&&frame-last_frame<=1&&tick>=last_tick&&
            tick-last_tick<=250&&last_tick-first_tick>=250&&matches(matrix);
    }
};

// Capture the last original flythrough pose before PlayFlowModel::InitComplete
// selects the native overhead view. A stale, stationary or unrelated sample
// can never replace the normal settled-camera path.
struct EntryFlightPose {
    std::array<float,16> last{},first{};
    uintptr_t model=0,camera=0;
    uint64_t generation=0,space=0,last_frame=0,last_tick=0,finished=0;
    unsigned samples=0;
    bool moved=false;

    bool same(uintptr_t owner,uintptr_t source,uint64_t scene,uint64_t reference) const {
        return owner&&source&&model==owner&&camera==source&&generation==scene&&space==reference;
    }

    void observe(const float* matrix,uintptr_t owner,uintptr_t source,uint64_t scene,
                 uint64_t reference,uint64_t frame,uint64_t tick) {
        if(!owner||!source||!InitialStockAnchor::finite(matrix)){*this={};return;}
        if(!same(owner,source,scene,reference)||finished||!samples||frame<last_frame||
           frame-last_frame>2||tick<last_tick||tick-last_tick>250){
            *this={};model=owner;camera=source;generation=scene;space=reference;
            std::copy_n(matrix,16,first.begin());
        }else if(frame==last_frame)return;
        std::copy_n(matrix,16,last.begin());
        const float dx=last[12]-first[12],dy=last[13]-first[13],dz=last[14]-first[14];
        moved=moved||dx*dx+dy*dy+dz*dz>.25f;
        last_frame=frame;last_tick=tick;if(samples<1024)++samples;
    }

    bool complete(uintptr_t owner,uintptr_t source,uint64_t scene,uint64_t reference,
                  uint64_t frame,uint64_t tick) {
        if(!same(owner,source,scene,reference)||samples<3||!moved)return false;
        if(!finished){
            if(frame<last_frame||frame-last_frame>2||tick<last_tick||tick-last_tick>250)return false;
            finished=tick;
        }
        // Keep the last flight pose through the short HUD handover, including
        // both eyes. An absent UI owner must never leave a permanent freeze.
        return tick>=finished&&tick-finished<=2000;
    }
};
}
