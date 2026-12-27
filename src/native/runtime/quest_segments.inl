// Each file uses the already supported TS3XR01 format. The cadence boundary
// shared by two files joins the last old XR row with the first new interval.
inline uint32_t segment{};
inline uint32_t rotate_at = capacity - 64;
inline bool segmented{};

struct Mapping {
    HANDLE file = INVALID_HANDLE_VALUE;
    Storage* storage{};
};

inline Mapping open_segment(uint32_t index) noexcept {
    wchar_t path[2048]{};
    const auto size = DWORD(0);
    if (!size || size >= std::size(path) - 48) return {};
    const int n = index ? std::swprintf(path+size, std::size(path)-size, L"\\quest-timeline-%08lu.bin",
                                        static_cast<unsigned long>(index))
                        : std::swprintf(path+size, std::size(path)-size, L"\\quest-timeline.bin");
    if (n <= 0) return {};
    HANDLE next = CreateFileW(path, GENERIC_READ | GENERIC_WRITE, FILE_SHARE_READ | FILE_SHARE_WRITE,
                              nullptr, CREATE_NEW, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (next == INVALID_HANDLE_VALUE) return {};
    HANDLE mapping = CreateFileMappingW(next, nullptr, PAGE_READWRITE, 0, sizeof(Storage), nullptr);
    Storage* view = nullptr;
    if (mapping) {
        view = static_cast<Storage*>(MapViewOfFile(mapping, FILE_MAP_WRITE, 0, 0, sizeof(Storage)));
        CloseHandle(mapping);
    }
    if (view) return {next,view};
    CloseHandle(next);
    DeleteFileW(path);
    return {};
}

inline void publish_mapping(const Mapping& next, int64_t frequency, int64_t qpc, int64_t utc) noexcept {
    file = next.file;
    storage = next.storage;
    auto& h = storage->header;
    h.frequency = frequency;
    h.anchor_qpc = qpc;
    h.anchor_utc = utc;
    h.version = 1;
    h.limit = capacity;
    h.cadence_size = sizeof(Cadence);
    h.xr_size = sizeof(Xr);
    h.pid = GetCurrentProcessId();
    h.owner = GetCurrentThreadId();
}

inline bool close_segment(bool terminal) noexcept {
    auto& h = storage->header;
    InterlockedExchange(&h.sealed, 1);
    // Windows writes closed mapping views lazily. A normal final stop also
    // explicitly flushes the terminal file. The host verifies every segment.
    if (terminal && (!FlushViewOfFile(storage, sizeof(Storage)) || !FlushFileBuffers(file))) {
        InterlockedOr(&h.overflow, 8);
        InterlockedExchange(&h.sealed, 0);
    }
    const bool clean = h.sealed != 0;
    UnmapViewOfFile(storage);
    CloseHandle(file);
    storage = nullptr;
    file = INVALID_HANDLE_VALUE;
    return clean;
}

inline void rotate_after_cadence(const Cadence& boundary) noexcept {
    const auto& h = storage->header;
    if (!segmented || h.overflow || (uint32_t(h.cadence_count) < rotate_at && uint32_t(h.xr_count) < rotate_at))
        return;
    const auto next = open_segment(segment+1);
    if (!next.storage) {
        InterlockedOr(&storage->header.overflow, 4);
        return;
    }
    const int64_t frequency = h.frequency, qpc = h.anchor_qpc, utc = h.anchor_utc;
    const Cadence shared = boundary;
    close_segment(false);
    publish_mapping(next,frequency,qpc,utc);
    storage->cadence[0] = shared;
    storage->header.features = shared.features;
    InterlockedExchange(&storage->cadence[0].commit, 1);
    InterlockedExchange(&storage->header.cadence_count, 1);
    ++segment;
    MemoryBarrier();
    std::memcpy(storage->header.magic, "TS3XR01", 8);
}
