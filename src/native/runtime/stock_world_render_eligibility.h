#pragma once
#include <cstdint>

namespace ts3vr {
// Original 6F1D90 tests self+29D at 6F1DD4. Zero takes the
// non-World return at 6F1DF1. Require the same witness at both
// callback boundaries AND no actual original World consumer.
// An unexplained missing consumer must still fail the Eye gate.
constexpr bool stock_original_declined_world(uint8_t before, uint8_t after,
                                             uint64_t original_consumers) {
    return before == 0 && after == 0 && original_consumers == 0;
}
}
