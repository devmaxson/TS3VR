#pragma once
#include "game_build.h"
#include <string>

namespace ts3vr {

class StartReport {
public:
    StartReport() = default;
    StartReport(const StartReport&) = delete;
    StartReport& operator=(const StartReport&) = delete;
    ~StartReport();
    void open(const std::filesystem::path& directory) noexcept;
    void write(const char* event) noexcept;
    static constexpr DWORD support_limit = 256 * 1024;
    static constexpr DWORD limit = 16 * 1024;
    static constexpr DWORD history_limit = 1024 * 1024;
    static constexpr DWORD interruption_limit = 256 * 1024;
private:
    std::filesystem::path support_;
    std::string context_;
    SRWLOCK lock_ = SRWLOCK_INIT;
    std::filesystem::path performance_;
    HANDLE file_ = INVALID_HANDLE_VALUE;
    HANDLE session_ = INVALID_HANDLE_VALUE;
    ULONGLONG started_ = 0;
    DWORD bytes_ = 0;
};

void begin_start_report() noexcept;
void WINAPI report_event(const char* event) noexcept;
} // namespace ts3vr
