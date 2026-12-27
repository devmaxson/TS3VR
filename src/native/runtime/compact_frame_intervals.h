#pragma once
#include <array>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <iomanip>
#include <vector>

namespace ts3vr {
// This recorder is used by the private long-play launcher. Benchmarks with
// phase instrumentation retain the existing full-schema recorder.
class CompactFrameIntervals {
    struct Interval {
        uint64_t utc;
        double cadence;
        double threadCpu;
    };
    std::vector<Interval> intervals;
    uint64_t rejected{};
    bool failed{};

public:
    static constexpr size_t capacity = 262144;
    static constexpr size_t reservedBytes = capacity * sizeof(Interval);
    static_assert(reservedBytes == 6 * 1024 * 1024);

    void begin() noexcept {
        try {
            intervals.reserve(capacity);
        } catch (...) {
            failed = true;
        }
    }

    void append(uint64_t utc, double cadence, double threadCpu) noexcept {
        if (failed) return;
        if (intervals.size() == capacity) {
            ++rejected;
            return;
        }
        intervals.push_back({utc, cadence, threadCpu});
    }

    size_t completed() const noexcept { return intervals.size(); }
    uint64_t overflow() const noexcept { return rejected; }
    bool allocation_failed() const noexcept { return failed; }

    bool seal(const std::filesystem::path& folder) const {
        // The original final filename is the shut-down acknowledgement.
        // Publish it only after closing a complete, readable CSV.
        const auto pending = folder / L"frame-samples.csv.pending";
        const auto published = folder / L"frame-samples.csv";
        std::ofstream out(pending, std::ios::trunc);
        if (!out) return false;
        out << "# bounded_completed_intervals=" << completed() << ",overflow=" << overflow()
            << ",allocation_failed=" << allocation_failed() << ",last_partial_interval_discarded=1\n"
            << "end_unix_ms,cadence_ms,render_thread_cpu_ms\n" << std::fixed << std::setprecision(6);
        for (const auto& row : intervals) {
            out << double(row.utc - 116444736000000000ULL) / 10000.0 << ','
                << row.cadence << ',' << row.threadCpu << '\n';
        }
        out.close();
        if (!out) return false;
        std::filesystem::rename(pending, published);
        return true;
    }
};
}

