#pragma once
#include <atomic>

namespace ts3vr {

inline std::atomic<unsigned> sim_grip_mask{0};
// At most the approved flight duration plus the first free frame.
inline std::atomic<unsigned long long> sim_grip_release_until[2]{};
inline bool sim_grip_holds(unsigned hand) {
    return (sim_grip_mask.load() & (1u<<hand)) != 0;
}
inline int sim_grip_first_hand() {
    const auto mask=sim_grip_mask.load();
    return mask & 1 ? 0 : mask & 2 ? 1 : -1;
}

inline unsigned sim_grip_ray_hand(unsigned preferred) {
    const auto mask=sim_grip_mask.load();
    return preferred<2 && mask==(1u<<preferred) ? 1-preferred : preferred;
}

} // namespace ts3vr
