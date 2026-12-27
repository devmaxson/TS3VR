#pragma once

#include <array>
#include <cstdint>
#include "controller_interaction.h"

namespace ts3vr {

class FrontendRayHand {
public:
    struct Input { bool tracked=false; std::uint8_t buttons=0; float stick=0; };

    void reset(ControllerHand preferred) {
        hand_=preferred;
        armed_=false;
    }

    ControllerHand update(const std::array<Input,2>& hands, ControllerHand transaction, bool focused) {
        if (!focused) {
            armed_=false;
            return hand_;
        }
        std::array<bool,2> deliberate{};
        for (unsigned i=0;i<2;++i) {
            const auto& input=hands[i];
            deliberate[i]=armed_ && previous_[i].tracked && input.tracked &&
                ((input.buttons & ~previous_[i].buttons) || (input.stick>=.65f && stick_ready_[i]));
            if (!armed_ || !input.tracked || !previous_[i].tracked || input.stick>=.65f) {
                stick_ready_[i]=input.tracked && input.stick<.30f;
            } else if (input.stick<.30f) {
                stick_ready_[i]=true;
            }
        }
        previous_=hands;
        armed_=true;
        if (transaction!=ControllerHand::None) {
            hand_=transaction;
        } else if (deliberate[0]!=deliberate[1]) {
            hand_=deliberate[0]?ControllerHand::Left:ControllerHand::Right;
        }
        return hand_;
    }

private:
    ControllerHand hand_=ControllerHand::Right;
    std::array<Input,2> previous_{};
    std::array<bool,2> stick_ready_{};
    bool armed_=false;
};
}
