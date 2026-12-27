#pragma once
#include <windows.h>
#include <cstring>
namespace ts3vr {
// WorldEye only. Narrow the stock horizontal opacity transition without touching
// the game camera, model selection, streaming distances or shadow configuration.
inline bool make_eye_tree_fade_config(const void* source,void* destination)noexcept {
    if(!source||!destination||source==destination)return false;
    __try {
        const auto* bytes=static_cast<const unsigned char*>(source);
        if(bytes[0x3c]>1)return false;
        std::memcpy(destination,source,0x40);
        if(bytes[0x3c]) {
            constexpr float narrow[4]={.16f,.60f,.16f,.60f};
            std::memcpy(static_cast<unsigned char*>(destination)+0x1c,narrow,sizeof narrow);
        }
        return true;
    } __except(EXCEPTION_EXECUTE_HANDLER) {return false;}
}
}
