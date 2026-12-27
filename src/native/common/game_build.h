#pragma once

#include <windows.h>
#include <filesystem>

namespace ts3vr {

using StartSink = void (WINAPI*)(const char*);
struct GameBuild {
    const char* profile = nullptr;
    const char* reason = "unreadable-executable";
    char sha256[65]{};
};

// For the native process pass its own GetModuleFileName, never a path from Start.ini.
GameBuild inspect_game_build(const std::filesystem::path& executable) noexcept;
bool current_game_supported() noexcept;

// Only fixed event codes and numeric results belong here. No user-controlled text.
void attach_start_sink(StartSink sink) noexcept;
void start_event(const char* event) noexcept;
void start_result(const char* stage, int code) noexcept;

} // namespace ts3vr
