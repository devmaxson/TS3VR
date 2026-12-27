#pragma once
#include <filesystem>
#include <system_error>

namespace ts3vr {

// Create only missing path components. The test environment run hierarchy may
// already exist under Documents; do not request writes to those ancestors.
inline bool ensure_directory(const std::filesystem::path& directory, std::error_code& error) {
    namespace fs = std::filesystem;
    const auto status = fs::status(directory, error);
    if (fs::is_directory(status)) {
        error.clear();
        return true;
    }
    if (fs::exists(status)) {
        error = std::make_error_code(std::errc::not_a_directory);
        return false;
    }
    if (error && error != std::errc::no_such_file_or_directory) return false;
    error.clear();
    const auto parent = directory.parent_path();
    if (!parent.empty() && parent != directory && !ensure_directory(parent, error)) return false;
    if (fs::create_directory(directory, error)) return true;
    // Another writer may have created the same directory in the meantime.
    std::error_code check;
    if (fs::is_directory(directory, check)) {
        error.clear();
        return true;
    }
    if (!error) error = check ? check : std::make_error_code(std::errc::not_a_directory);
    return false;
}

inline void ensure_directory(const std::filesystem::path& directory) {
    std::error_code error;
    if (!ensure_directory(directory, error)) throw std::filesystem::filesystem_error(
        "create directory", directory, error);
}

} // namespace ts3vr
