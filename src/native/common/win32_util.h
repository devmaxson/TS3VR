#pragma once

#include <windows.h>

#include <filesystem>
#include <string>

namespace ts3vr {

std::filesystem::path module_directory(HMODULE module = nullptr);
std::string utf8(const std::wstring& value);
std::wstring wide(const std::string& value);
std::string windows_error(DWORD error = GetLastError());

}  // namespace ts3vr
