#include "detail_policy.h"
#include "fertige_nachbarn.inl"
namespace adaptive_lots {
thread_local History history{};
thread_local uint64_t referenceGeneration = ~uint64_t{0};
thread_local unsigned* limit{};
thread_local unsigned mode = 1, serial{};
thread_local ULONGLONG nextPoll{};
thread_local uint64_t decisions{}, invalid{}, changes{}, builds{}, editBypass{};
thread_local std::array<uint64_t, finished_neighbors::Capacity+1> slotsSeen{};
thread_local std::array<uint64_t, MaximumSlots+1> specialSeen{};
thread_local unsigned lastApplied{};

bool requested() {
    static const bool enabled = [] {
        wchar_t value[4]{};
        const auto count = GetEnvironmentVariableW(L"TS3VR_LOT_ADAPTIVE", value, 4);
        return (count == 1 && value[0] == L'1') || (count == 2 && value[0] == L'A' && value[1] == L'B');
    }();
    return enabled;
}

bool study() {
    static const bool enabled = [] {
        wchar_t value[4]{};
        return GetEnvironmentVariableW(L"TS3VR_LOT_ADAPTIVE",value,4) == 2 &&
               value[0] == L'A' && value[1] == L'B';
    }();
    return enabled;
}

void write(std::ostream& out) {
    out << mode << ' ' << decisions << ' ' << changes << ' ' << builds << ' ' << invalid << ' ' << editBypass;
    for (auto v : slotsSeen) out << ' ' << v;
    for (auto v : specialSeen) out << ' ' << v;
    out << '\n';
}

void poll() noexcept {
    if (!study() || !window_support_active() || idle_textures::receipts.empty()) return;
    const auto now = GetTickCount64();
    if (now < nextPoll) return;
    nextPoll = now + 160;
    try {
        std::ifstream request(idle_textures::receipts / "adaptive-mode.request");
        unsigned id{}, value{};
        if (!(request >> id >> value) || id <= serial || value > 1) return;
        if (mode != value) {
            history = {};
            lastApplied = 0;
        }
        mode = value;
        serial = id;
        std::ofstream out(idle_textures::receipts / ("adaptive-" + std::to_string(id) + ".ack"));
        write(out);
    } catch (...) {}
}

void seal() noexcept {
    if (!requested() || !decisions || idle_textures::receipts.empty()) return;
    try {
        std::ofstream out(idle_textures::receipts / "adaptive-lots.tsv");
        write(out);
    } catch (...) {}
}

// On the lowest graphics preset the protected home can consume the
// entire allowance, even hundreds of metres away. Use the existing
// validated caller-local limit, never the player's saved graphics value.
// Keep the original winners and let Stock rank *only* the extra tail.
bool near_capacity(StockExactLotRawRecord* records, size_t length, unsigned cap,
                   float radiusSq, unsigned& effective) noexcept {
    if (!limit || *limit!=cap || !cap || cap>=3 || length<=cap || length>MaximumLots ||
        !stock_hmd_view_admission_candidate || !god_navigation_ready ||
        !openxr_vulkan_world_thread(active_d3d9_device) || !requested() || study()) return false;
    unsigned protectedCount=0;
    for(unsigned i=0;i<cap;++i)
        if(records[i].transient_state>0)++protectedCount;
    if(!protectedCount)return false;
    unsigned nearby=0;
    for(size_t i=cap;i<length;++i){
        const auto& item=records[i];
        if(item.lot && !item.transient_state && std::isfinite(item.raw_distance_sq)
           && item.raw_distance_sq>=0.f && item.raw_distance_sq<radiusSq &&
           item.raw_distance_sq<45.f*45.f && ++nearby>=3-cap)break;
    }
    if(!nearby)return false;
    const unsigned goal=cap+nearby;
    original_stock_lot_partial_sort(records+cap,records+goal,records+length);
    finished_neighbors::clear();
    effective=*limit=goal;
    static thread_local bool reported=false;
    if(!reported){
        reported=true;
        Log::instance().write("lot-near-capacity","protected prefix retained, local limit="+std::to_string(goal));
    }
    return true;
}

template<class Visibility>
bool apply(StockExactLotRawRecord* records, size_t length, unsigned cap, float radiusSq,
           const SimsVector3& center, const SimsVector3& interest, Visibility&& currentVisibility, unsigned& effective) noexcept {
    finished_neighbors::Pass pass;
    if (!requested() || !limit || *limit != cap || (cap != 4 && cap != MaximumSlots) ||
        length < cap || length > MaximumLots || !god_navigation_ready ||
        !openxr_vulkan_world_thread(active_d3d9_device)) return false;
    if (!std::isfinite(center.x) || !std::isfinite(center.z)) return false;
    if (referenceGeneration != stereo_reference_space_generation) {
        history = {};
        referenceGeneration = stereo_reference_space_generation;
    }
    float factor{};
    {
        std::lock_guard<std::mutex> lock(god_navigation_mutex);
        factor = stereo_world_units_per_meter * god_navigation.scale;
    }
    if (!std::isfinite(factor) || factor <= 0) { ++invalid; history = {}; return false; }
    // A six-slot ceiling is useful near a currently attended lot. In an aerial city view
    // keep the tested four-slot policy and its original distance thresholds.
    static thread_local bool frontage = false;
    bool nearPriority = false;
    if (cap == MaximumSlots) {
        const float margin = frontage ? 5.f : 1.f;
        const float height = frontage ? 26.f : 20.f;
        for (size_t i = 0; i < length && !nearPriority; ++i) {
            const auto& r = records[i];
            if (r.transient_state != 3 || !r.lot || !selector_work::check(r.lot,0x24c)) continue;
            SimsVector3 lo{}, hi{};
            const auto* lot = static_cast<const unsigned char*>(r.lot);
            std::memcpy(&lo,lot+0x230,sizeof lo);
            std::memcpy(&hi,lot+0x240,sizeof hi);
            nearPriority = center.x >= lo.x-margin && center.x <= hi.x+margin &&
                           center.z >= lo.z-margin && center.z <= hi.z+margin &&
                           center.y >= lo.y-2.f && center.y <= hi.y+height;
        }
    }
    if (frontage != nearPriority) history = {};
    frontage = nearPriority;
    const bool street = frontage;
    const unsigned slotGoal = street ? MaximumSlots : 4;
    const float lookX = interest.x-center.x, lookZ = interest.z-center.z;
    const float lookLength = std::hypot(lookX,lookZ);
    const auto range = radii(factor, street);
    std::array<Lot, MaximumLots> candidates{};
    std::array<uint64_t, MaximumLots> identities{};
    std::array<size_t, finished_neighbors::Capacity> ordinary{};
    unsigned availableOrdinary=0;
    size_t eligible = 0, count = 0;
    unsigned ordinaryCount = 0, protectedSlots = 0, protectedPrefix = 0;
    for (size_t i = 0; i < length; ++i) {
        const auto& record = records[i];
        if (!record.lot || (record.transient_state <= 0 &&
            !(std::isfinite(record.raw_distance_sq) && record.raw_distance_sq < radiusSq))) continue;
        const bool inside = eligible++ < cap;
        if (record.transient_state != 0) {
            // Widening is reserved for another experiment. Keep the actual Stock winners.
            if (!inside) { ++invalid; history = {}; return false; }
            ++protectedSlots;
            protectedPrefix = static_cast<unsigned>(eligible);
            continue;
        }
        const auto* lot = static_cast<const unsigned char*>(record.lot);
        if (!selector_work::check(lot,0x368)) { ++invalid; history = {}; return false; }
        SimsVector3 lo{}, hi{};
        uint64_t id{};
        std::memcpy(&lo,lot+0x230,sizeof lo);
        std::memcpy(&hi,lot+0x240,sizeof hi);
        std::memcpy(&id,lot+0x48,sizeof id);
        if (!id || !std::isfinite(lo.x) || !std::isfinite(lo.z) ||
            !std::isfinite(hi.x) || !std::isfinite(hi.z) || lo.x > hi.x || lo.z > hi.z) {
            ++invalid; history = {}; return false;
        }
        const float dx = center.x - std::clamp(center.x,lo.x,hi.x);
        const float dz = center.z - std::clamp(center.z,lo.z,hi.z);
        const float distance = std::sqrt(dx*dx + dz*dz);
        if (!std::isfinite(distance)) { ++invalid; history = {}; return false; }
        bool visible = false;
        if (distance <= range.leave) currentVisibility(record.lot,visible);
        if (street && visible && distance > 25.f && lookLength > .01f) {
            // A broad Stock-visibility flag can include a lot beside or behind the
            // headset. Only use the optional street slots for frontage in view.
            const float dxMid = (lo.x+hi.x)*.5f-center.x, dzMid = (lo.z+hi.z)*.5f-center.z;
            visible = dxMid*lookX + dzMid*lookZ >= .45f*lookLength*std::hypot(dxMid,dzMid);
        }
        identities[count] = id;
        candidates[count++] = {id,i,distance,visible};
        if (eligible<=finished_neighbors::Capacity)ordinary[availableOrdinary++]=i;
        if (inside)++ordinaryCount;
    }
    if (eligible < cap || !ordinaryCount || !count) { history = {}; return false; }
    if (mode == 0) {
        // Use the same two-slot neighborhood rule as the reference. Keep the
        // original first two by ordinal and retain any later special winner.
        if (protectedPrefix > 2) return false;
        neighborhood::select(records,length,2,radiusSq,center);
        effective = 2;
        *limit = 2;
        return true;
    }
    std::sort(identities.begin(),identities.begin()+count);
    if (std::adjacent_find(identities.begin(),identities.begin()+count)!=identities.begin()+count) {
        ++invalid;
        history = {};
        return false;
    }
    // Stock special-state winners retain their ordinals, even when they exceed
    // the normal four-slot target.
    const unsigned normalSlots = (std::min)(ordinaryCount, (std::max)(slotGoal,protectedSlots+1)-protectedSlots);
    auto choices = select(candidates.data(),count,normalSlots,factor,GetTickCount64(),history,street);
    if (!choices.count) return false;
    // Retain the Stock order of special records and the first occupied ordinal.
    // Swap only ordinary records having the same original admission predicate.
    const unsigned natural = (std::max)({2u,protectedSlots + choices.count,protectedPrefix});
    if(detail_trial::enabled() && street && cap==MaximumSlots && natural==protectedSlots+choices.count){
        finished_neighbors::append(choices,candidates.data(),count,records,protectedSlots,availableOrdinary,
                                   range.leave,center,factor,true);
        pass.accepted=true;
    }
    const unsigned desired = (std::max)({2u,protectedSlots + choices.count,protectedPrefix});
    auto locations = choices.ordinary;
    for (unsigned n = 0; n < choices.count; ++n) {
        const auto from = locations[n];
        const auto target = ordinary[n];
        if (from == target) continue;
        std::swap(records[from].rank,records[target].rank);
        std::swap(records[from],records[target]);
        for (unsigned remaining = n + 1; remaining < choices.count; ++remaining)
            if (locations[remaining] == target) locations[remaining] = from;
    }
    effective = desired;
    *limit = desired;
    if (++decisions == 1) Log::instance().write("lot-adaptive", "active on validated Vulkan device and live XR session owner");
    ++slotsSeen[desired];
    ++specialSeen[protectedSlots];
    if (lastApplied && desired != lastApplied) ++changes;
    lastApplied = desired;
    return true;
}
}
