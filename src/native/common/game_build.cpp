#include "game_build.h"

#include <bcrypt.h>
#include <atomic>
#include <cstdio>
#include <cstring>
#include <iterator>

namespace ts3vr {
namespace {
struct Profile {
    const char* name;
    const wchar_t* executable;
    const char* core_hash;
    const char* packages[3];
};
constexpr Profile profiles[]{
#include "game_profiles.inc"
};
constexpr const wchar_t* packages[]{L"scripts.package", L"simcore.package", L"gameplay.package"};
constexpr const char* mismatches[]{"scripts-unverified","simcore-unverified","gameplay-unverified"};
std::atomic<StartSink> sink{nullptr};

struct Digest {
    HANDLE file = INVALID_HANDLE_VALUE;
    BCRYPT_ALG_HANDLE alg = nullptr;
    BCRYPT_HASH_HANDLE hash = nullptr;
    ~Digest() {
        if (hash) BCryptDestroyHash(hash);
        if (alg) BCryptCloseAlgorithmProvider(alg,0);
        if (file != INVALID_HANDLE_VALUE) CloseHandle(file);
    }
};
bool sha256(const std::filesystem::path& path, char (&output)[65]) noexcept {
    Digest d;
    d.file = CreateFileW(path.c_str(), GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_DELETE, nullptr,
        OPEN_EXISTING, FILE_FLAG_SEQUENTIAL_SCAN, nullptr);
    LARGE_INTEGER size{};
    if (d.file == INVALID_HANDLE_VALUE || !GetFileSizeEx(d.file,&size) ||
        size.QuadPart <= 0 || size.QuadPart > 256LL * 1024 * 1024 ||
        BCryptOpenAlgorithmProvider(&d.alg,BCRYPT_SHA256_ALGORITHM,nullptr,0) < 0 ||
        BCryptCreateHash(d.alg,&d.hash,nullptr,0,nullptr,0,0) < 0) return false;
    BYTE block[32768], value[32];
    DWORD read = 0;
    for (;;) {
        if (!ReadFile(d.file,block,sizeof(block),&read,nullptr)) return false;
        if (!read) break;
        if (BCryptHashData(d.hash,block,read,0) < 0) return false;
    }
    if (BCryptFinishHash(d.hash,value,sizeof(value),0) < 0) return false;
    constexpr char digits[]="0123456789ABCDEF";
    for (size_t i=0; i<sizeof(value); ++i) {
        output[2*i]=digits[value[i]>>4];
        output[2*i+1]=digits[value[i]&15];
    }
    output[64]=0;
    return true;
}
} // namespace

GameBuild inspect_game_build(const std::filesystem::path& executable) noexcept {
    GameBuild result;
    try {
        if (!sha256(executable,result.sha256)) return result;
        result.reason = "unknown-executable";
        for (const auto& profile: profiles) {
            if (_wcsicmp(executable.filename().c_str(),profile.executable) != 0 ||
                strcmp(result.sha256,profile.core_hash) != 0) continue;
            for (size_t i=0;i<std::size(packages);++i) {
                char digest[65]{};
                if (!sha256(executable.parent_path()/packages[i],digest) ||
                    strcmp(profile.packages[i],digest) != 0) {
                    result.reason = mismatches[i];
                    return result;
                }
            }
            result.profile=profile.name;
            result.reason="verified";
            break;
        }
    } catch (...) { result.reason="build-check-failed"; }
    return result;
}

bool current_game_supported() noexcept {
    wchar_t path[32768];
    const auto size=GetModuleFileNameW(nullptr,path,DWORD(std::size(path)));
    try {
        return size && size<std::size(path) && inspect_game_build(path).profile != nullptr;
    } catch (...) { return false; }
}

void attach_start_sink(StartSink callback) noexcept { sink.store(callback); }
void start_event(const char* event) noexcept {
    if (const auto callback=sink.load()) callback(event);
}
void start_result(const char* stage, int code) noexcept {
    char message[96]{};
    if (sprintf_s(message,"%s=%d",stage,code)>0) start_event(message);
}
} // namespace ts3vr
