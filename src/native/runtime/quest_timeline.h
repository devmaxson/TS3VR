#pragma once
#include <windows.h>
#include <cstdint>
#include <cstring>
#include <cwchar>
#include <iterator>

namespace ts3vr::quest_timeline {
constexpr uint32_t capacity = 262144;
constexpr uint32_t has_pose = 1, async_wait = 2, stereo = 4, ended = 8;
constexpr uint32_t owner_input = 1, upload = 2, dds_reserve = 4, index_filter = 8, near_lots = 16;

struct alignas(8) Header {
    char magic[8];
    uint32_t version, limit, cadence_size, xr_size;
    int64_t frequency, anchor_qpc, anchor_utc;
    volatile LONG sealed, cadence_count, xr_count, overflow, features;
    uint32_t pid, owner;
    uint32_t reserved;
};
struct alignas(8) Cadence {
    volatile LONG commit;
    uint32_t features;
    uint64_t present;
    int64_t qpc;
    uint64_t cpu_ticks;
};
struct alignas(8) Xr {
    volatile LONG commit;
    uint32_t flags, waiter, session_state;
    uint64_t present, view_sequence, rendered_sequence, generation;
    int64_t finished, wait_begin, wait_end, take_begin, take_end, join_begin, join_end, locate,
        swap_left, swap_right, end_begin, predicted, period;
    int32_t wait_result, frame_result;
    uint32_t tracking;
    int32_t swap_result[2];
    uint16_t dimensions[4];
    float poses[14];
};
static_assert(sizeof(Header) == 80 && sizeof(Cadence) == 32 && sizeof(Xr) == 240);
struct Storage { Header header; Cadence cadence[capacity]; Xr xr[capacity]; };
inline HANDLE file = INVALID_HANDLE_VALUE;
inline Storage* storage{};
inline bool attempted{};
inline thread_local uint64_t present{};
inline thread_local Xr current{};
inline thread_local int64_t join_begin{}, join_end{};

inline bool enabled() noexcept {
    static const bool value = [] {
        wchar_t flag[2]{};
        return (flag[0]=L'0', flag[1]=0, DWORD(1)) == 1 && flag[0] == L'1' &&
               DWORD(0) > 0;
    }();
    return value;
}
inline int64_t stamp() noexcept {
    if (!enabled()) return 0;
    LARGE_INTEGER value{};
    QueryPerformanceCounter(&value);
    return value.QuadPart;
}
#include "quest_segments.inl"
inline void initialize() noexcept {
    if (attempted || !enabled()) return;
    attempted = true;
    wchar_t flag[2]{};
    segmented = (flag[0]=L'0', flag[1]=0, DWORD(1)) == 1 && flag[0] == L'1';
    if (segmented) {
        wchar_t test[2]{};
        // Exercise rotation in the private test environment only.
        if (DWORD(0) == 1 && test[0] == L'1') rotate_at = 1200;
    }
    const auto first = open_segment(0);
    if (!first.storage) return;
    LARGE_INTEGER frequency{};
    QueryPerformanceFrequency(&frequency);
    const auto qpc = stamp();
    FILETIME utc{};
    GetSystemTimePreciseAsFileTime(&utc);
    publish_mapping(first,frequency.QuadPart,qpc,(uint64_t(utc.dwHighDateTime) << 32) | utc.dwLowDateTime);
    auto& h = storage->header;
    MemoryBarrier();
    std::memcpy(h.magic, "TS3XR01", 8);
}
inline bool owned() noexcept { return storage && storage->header.owner == GetCurrentThreadId(); }
inline void cadence(uint64_t id, uint64_t cpu, uint32_t features) noexcept {
    if (!owned()) return;
    auto& h = storage->header;
    const LONG index = h.cadence_count;
    if (index >= LONG(capacity)) { InterlockedOr(&h.overflow, 1); return; }
    auto& row = storage->cadence[index];
    row.qpc = stamp();
    row.present = id;
    row.cpu_ticks = cpu;
    row.features = features;
    if (features != uint32_t(h.features)) InterlockedOr(&h.features, features);
    InterlockedExchange(&row.commit, index + 1);
    InterlockedExchange(&h.cadence_count, index + 1);
    if (segmented) rotate_after_cadence(row);
}
inline void publish(int32_t result, bool end_called, bool stereo_sent, int64_t finished) noexcept {
    if (!owned()) return;
    auto& h = storage->header;
    const LONG index = h.xr_count;
    if (index >= LONG(capacity)) { InterlockedOr(&h.overflow, 2); return; }
    current.finished = finished;
    current.present = present;
    current.frame_result = result;
    if (end_called) current.flags |= ended;
    if (stereo_sent) current.flags |= stereo;
    auto& row = storage->xr[index];
    row = current;
    InterlockedExchange(&row.commit, index + 1);
    InterlockedExchange(&h.xr_count, index + 1);
}
inline void seal() noexcept {
    if (!owned()) return;
    close_segment(true);
}
}
