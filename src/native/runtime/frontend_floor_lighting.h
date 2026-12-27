#pragma once

#include <algorithm>
#include <cmath>

namespace ts3vr {

struct FrontendFloorLighting {
    float sweep[4]{};
    float clouds[4]{};
};

inline FrontendFloorLighting frontend_floor_lighting(float loadingSeconds,float roomSeconds) {
    constexpr float columnSeconds=.38f;
    constexpr int firstColumn=-8, lastColumn=8;
    constexpr float sweepSeconds=(lastColumn-firstColumn+1)*columnSeconds;
    constexpr float holdSeconds=.44f, wipeSeconds=.94f, restSeconds=.76f;
    constexpr float cycleSeconds=sweepSeconds+holdSeconds+wipeSeconds+restSeconds;
    const float clock=std::fmod((std::max)(0.f,loadingSeconds),cycleSeconds);
    const auto smooth=[](float x) {
        const float u=std::clamp(x,0.f,1.f);
        return u*u*(3.f-2.f*u);
    };

    const int column=(std::min)(firstColumn+static_cast<int>(clock/columnSeconds),lastColumn);
    const float age=clock-float(column-firstColumn)*columnSeconds;
    const float wipe=std::clamp((clock-sweepSeconds-holdSeconds)/wipeSeconds,0.f,1.f);
    const float cutoff=float(lastColumn)+.65f-wipe*float(lastColumn-firstColumn+2);
    const bool forward=clock<sweepSeconds;
    const bool holding=clock>=sweepSeconds && clock<sweepSeconds+holdSeconds;
    const float litColumn=forward?float(column):holding?float(lastColumn+1):cutoff;
    const auto pulse=[&smooth](float elapsed) {
        return smooth(elapsed/.18f)*(1.f-smooth((elapsed-.24f)/.51f));
    };
    const float flash=forward?pulse(age):
        .49f*smooth(wipe*14.f)*(1.f-smooth((wipe-.88f)/.12f));
    const float visited=forward?float(column)+(age>=.18f?.5f:-.5f):cutoff;
    // Keep the soft tail from the reference clip across column boundaries.
    const float tail=forward && column>firstColumn?pulse(age+columnSeconds):
        holding?pulse(columnSeconds+clock-sweepSeconds):0.f;
    const float drift=roomSeconds*.17f;
    return {
        {litColumn,visited,flash,tail},
        {std::sin(drift)*.16f,std::sin(drift*.71f)*.075f,0,0},
    };
}

struct FrontendPanelSize {
    float width, height;
};

inline FrontendPanelSize frontend_panel_size(unsigned sourceWidth,unsigned sourceHeight) {
    constexpr float maxWidth=2.16f;
    constexpr float maxHeight=1.35f;
    const float aspect=float(sourceWidth)/float(sourceHeight);
    const float width=(std::min)(maxWidth,maxHeight*aspect);
    return {width,width/aspect};
}

} // namespace ts3vr
