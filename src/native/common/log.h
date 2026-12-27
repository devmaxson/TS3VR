#pragma once

#include <windows.h>

#include <filesystem>
#include <mutex>
#include <atomic>
#include <string>
#include <cstdint>

namespace ts3vr {
struct LogIoMetrics {double total=0,lock_wait=0,write=0,flush=0,debug=0;uint64_t calls=0,flushes=0;};

class Log {
public:
    static Log& instance();
    void quiet() noexcept { quiet_.store(true); }
    ~Log();
    bool open(const std::filesystem::path& path);
    void write(const std::string& component, const std::string& message);
    std::filesystem::path path() const;
    static LogIoMetrics take_thread_io_metrics();

private:
    std::atomic<bool> quiet_{false};
    mutable std::mutex mutex_;
    HANDLE file_ = INVALID_HANDLE_VALUE;
    ULONGLONG last_flush_tick_ = 0;
    std::filesystem::path path_;
};

}  // namespace ts3vr
