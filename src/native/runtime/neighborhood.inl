namespace neighborhood {
struct Candidate {
    size_t slot{};
    double distance{};
};

struct Counts {
    uint64_t selectors{}, valid{}, changed{}, moved{}, special{}, gaze{}, invalid{};
};
thread_local Counts counts;

bool enabled() {
    static const bool requested = [] {
        wchar_t value[4]{};
        return GetEnvironmentVariableW(L"TS3VR_LOT_NEIGHBORHOOD", value, 4) == 1 && value[0] == L'1';
    }();
    return requested;
}

// Called after the original sorter. The admission radius, special records
// and number of winners remain owned by the game. All arrays die on return.
void select(StockExactLotRawRecord* records, size_t length, unsigned cap, float radiusSq,
            const SimsVector3& center) {
    if (!enabled() || !openxr_vulkan_world_thread(active_d3d9_device) || !god_navigation_ready ||
        cap == 0 || cap > 8 || length > 128 || !std::isfinite(center.x) || !std::isfinite(center.z))
        return;
    if (++counts.selectors == 1)
        Log::instance().write("lot-neighborhood", "active on validated Vulkan device and live XR session owner");
    std::array<Candidate,128> candidates{};
    std::array<size_t,8> winners{};
    size_t eligible = 0, ordinary = 0, admitted = 0;
    for (size_t i = 0; i < length; ++i) {
        const auto& entry = records[i];
        if (entry.transient_state <= 0 &&
            !(std::isfinite(entry.raw_distance_sq) && entry.raw_distance_sq < radiusSq)) continue;
        const bool chosen = admitted++ < cap;
        if (entry.transient_state != 0) {
            if (chosen) ++counts.special;
            continue;
        }
        const auto* lot = static_cast<const unsigned char*>(entry.lot);
        if (!lot || !selector_work::check(lot, 0x368)) { ++counts.invalid; return; }
        SimsVector3 low{}, high{};
        std::memcpy(&low, lot + 0x230, sizeof low);
        std::memcpy(&high, lot + 0x240, sizeof high);
        if (!std::isfinite(low.x) || !std::isfinite(high.x) || low.x > high.x ||
            !std::isfinite(low.z) || !std::isfinite(high.z) || low.z > high.z) { ++counts.invalid; return; }
        const double dx = double(center.x) - std::clamp(center.x, low.x, high.x);
        const double dz = double(center.z) - std::clamp(center.z, low.z, high.z);
        candidates[eligible++] = {i, dx*dx + dz*dz};
        if (chosen) winners[ordinary++] = i;
    }
    if (!ordinary || ordinary >= eligible) return;
    ++counts.valid;
    // Keep one Stock-priority ordinary winner when the pool can also keep a
    // neighborhood. Choose it from Stock's actual winners before partial_sort.
    const bool keepGaze = ordinary >= 2;
    if (keepGaze) ++counts.gaze;
    const size_t nearby = ordinary - size_t(keepGaze);
    auto first = candidates.begin() + size_t(keepGaze);
    std::partial_sort(first, first + nearby, candidates.begin() + eligible,
        [&](const Candidate& a, const Candidate& b) {
            if (a.distance != b.distance) return a.distance < b.distance;
            return std::less<const void*>{}(records[a.slot].lot, records[b.slot].lot);
        });
    // Exchange only the outgoing winners and incoming losers. Every original
    // record stays present once, with the rank of its destination slot.
    std::array<size_t,8> incoming{}, outgoing{};
    size_t in = 0, out = 0;
    for (size_t i = 0; i < ordinary; ++i) {
        const size_t slot = candidates[i].slot;
        if (std::find(winners.begin(), winners.begin() + ordinary, slot) == winners.begin()+ordinary)
            incoming[in++] = slot;
        bool retained = false;
        for (size_t j = 0; j < ordinary; ++j) retained |= candidates[j].slot == winners[i];
        if (!retained) outgoing[out++] = winners[i];
    }
    if (in != out) { ++counts.invalid; return; }
    counts.changed += in != 0;
    counts.moved += in;
    for (size_t i = 0; i < in; ++i) {
        auto& a = records[incoming[i]];
        auto& b = records[outgoing[i]];
        std::swap(a.rank, b.rank);
        std::swap(a, b);
    }
}
void seal() {  
}
}
