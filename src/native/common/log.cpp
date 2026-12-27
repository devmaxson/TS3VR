#include "ensure_directory.h"
#include "log.h"

#include <windows.h>

#include <chrono>
#include <iomanip>
#include <iostream>
#include <sstream>

namespace ts3vr {
namespace {
thread_local LogIoMetrics thread_io_metrics;
bool log_io_metrics_enabled(){static const bool enabled=[] {wchar_t v[4]{};return DWORD(0)>0&&v[0]==L'1';}();return enabled;}
double io_clock(){static const double frequency=[] {LARGE_INTEGER f{};QueryPerformanceFrequency(&f);return double(f.QuadPart);}();LARGE_INTEGER now{};QueryPerformanceCounter(&now);return double(now.QuadPart)*1000.0/frequency;}
}
LogIoMetrics Log::take_thread_io_metrics(){auto result=thread_io_metrics;thread_io_metrics={};return result;}

Log& Log::instance() {
    static Log value;
    return value;
}

bool Log::open(const std::filesystem::path& path) {
    std::lock_guard<std::mutex> guard(mutex_);
    std::error_code error;
    ts3vr::ensure_directory(path.parent_path(), error);
    path_ = path;
    if (file_ != INVALID_HANDLE_VALUE) {
        CloseHandle(file_);
    }
    file_ = CreateFileW(path.c_str(), FILE_APPEND_DATA, FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE,
                        nullptr, OPEN_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
    last_flush_tick_ = GetTickCount64();
    return file_ != INVALID_HANDLE_VALUE;
}

Log::~Log() {
    if (file_ != INVALID_HANDLE_VALUE) {
        FlushFileBuffers(file_);
        CloseHandle(file_);
    }
}

void Log::write(const std::string& component, const std::string& message) {
    if (quiet_.load(std::memory_order_relaxed)) return;
    const bool measured=log_io_metrics_enabled();const double entry=measured?io_clock():0;
    const auto now = std::chrono::system_clock::now();
    const auto milliseconds = std::chrono::duration_cast<std::chrono::milliseconds>(now.time_since_epoch()) % 1000;
    const std::time_t time = std::chrono::system_clock::to_time_t(now);
    std::tm local{};
    localtime_s(&local, &time);
    std::ostringstream line;
    line << std::put_time(&local, "%Y-%m-%dT%H:%M:%S") << '.' << std::setfill('0') << std::setw(3)
         << milliseconds.count() << " [pid=" << GetCurrentProcessId() << "][tid=" << GetCurrentThreadId() << "]["
         << component << "] " << message;

    const double wait_start=measured?io_clock():0;
    std::lock_guard<std::mutex> guard(mutex_);
    if(measured)thread_io_metrics.lock_wait+=io_clock()-wait_start;
    const std::string completed = line.str() + "\r\n";
    if (file_ != INVALID_HANDLE_VALUE) {
        DWORD written = 0;
        const double write_start=measured?io_clock():0;
        WriteFile(file_, completed.data(), static_cast<DWORD>(completed.size()), &written, nullptr);
        if(measured)thread_io_metrics.write+=io_clock()-write_start;
        const ULONGLONG now_tick = GetTickCount64();
        const bool critical = component.find("dred") != std::string::npos ||
            message.find("DXGI_ERROR_DEVICE") != std::string::npos ||
            message.find("device removed") != std::string::npos ||
            message.find("device_status") != std::string::npos ||
            message.find("frame failed") != std::string::npos;
        if (critical || now_tick - last_flush_tick_ >= 1000) {
            const double flush_start=measured?io_clock():0;
            FlushFileBuffers(file_);
            if(measured){thread_io_metrics.flush+=io_clock()-flush_start;++thread_io_metrics.flushes;}
            last_flush_tick_ = now_tick;
        }
    } else {
        std::cerr << line.str() << '\n';
    }
    const double debug_start=measured?io_clock():0;
    OutputDebugStringA(completed.c_str());
    if(measured){thread_io_metrics.debug+=io_clock()-debug_start;thread_io_metrics.total+=io_clock()-entry;++thread_io_metrics.calls;}
}

std::filesystem::path Log::path() const {
    std::lock_guard<std::mutex> guard(mutex_);
    return path_;
}

}  // namespace ts3vr
