// Only installed after the existing test environment desktop, job and private-profile checks.
namespace local_rules {
decltype(&CreateFileW) original_w{};
decltype(&CreateFileA) original_a{};
std::wstring stock_path, private_path;
std::atomic<bool> reported{false};

bool matches(const wchar_t* path, DWORD access, DWORD creation) noexcept {
    constexpr DWORD write_access=GENERIC_WRITE|GENERIC_ALL|FILE_WRITE_DATA|FILE_APPEND_DATA|DELETE;
    if (!path || (access&write_access) || creation!=OPEN_EXISTING) return false;
    const auto* last=path+wcslen(path);
    while(last!=path && last[-1]!=L'\\' && last[-1]!=L'/') --last;
    if (_wcsicmp(last,L"GraphicsRules.sgr")!=0) return false;
    wchar_t absolute[1024]{};
    const auto count=GetFullPathNameW(path,static_cast<DWORD>(std::size(absolute)),absolute,nullptr);
    return count && count<std::size(absolute) && _wcsicmp(absolute,stock_path.c_str())==0;
}
HANDLE read(DWORD access,DWORD share,LPSECURITY_ATTRIBUTES security,DWORD creation,DWORD flags,HANDLE templ) {
    // Preserve the game's error value across the one-time provenance log.
    const auto file=CreateFileW(private_path.c_str(),access,share,security,creation,flags,templ);
    const auto error=GetLastError();
    if (file!=INVALID_HANDLE_VALUE && !reported.exchange(true))
        Log::instance().write("local-sim-rules","read opened private rules for original GraphicsRules.sgr");
    SetLastError(error);
    return file;
}
HANDLE WINAPI file_w(LPCWSTR path,DWORD access,DWORD share,LPSECURITY_ATTRIBUTES security,DWORD creation,DWORD flags,HANDLE templ) {
    if (matches(path,access,creation)) {
        const auto file=read(access,share,security,creation,flags,templ);
        if (file!=INVALID_HANDLE_VALUE) return file;
    }
    return original_w(path,access,share,security,creation,flags,templ);
}
HANDLE WINAPI file_a(LPCSTR path,DWORD access,DWORD share,LPSECURITY_ATTRIBUTES security,DWORD creation,DWORD flags,HANDLE templ) {
    if(path) {
        const auto* last=path+strlen(path);
        while(last!=path && last[-1]!='\\' && last[-1]!='/') --last;
        if (_stricmp(last,"GraphicsRules.sgr")==0) {
            wchar_t text[1024]{};
            if (MultiByteToWideChar(CP_ACP,0,path,-1,text,static_cast<int>(std::size(text))) && matches(text,access,creation)) {
                const auto file=read(access,share,security,creation,flags,templ);
                if (file!=INVALID_HANDLE_VALUE) return file;
            }
        }
    }
    return original_a(path,access,share,security,creation,flags,templ);
}
void install(HMODULE image) {
    const auto source=std::wstring{};
    if (source.empty()) return;
    try {
        wchar_t exe[1024]{};
        const auto len=GetModuleFileNameW(image,exe,static_cast<DWORD>(std::size(exe)));
        if (!len || len>=std::size(exe)) return;
        const auto stock=std::filesystem::path(exe).parent_path()/L"GraphicsRules.sgr";
        const auto output=std::filesystem::path(std::wstring{})/L"private-GraphicsRules.sgr";
        if(!output.is_absolute() || !std::filesystem::is_regular_file(source) ||
           !std::filesystem::copy_file(source,output,std::filesystem::copy_options::none)) return;
        stock_path=stock.wstring();
        private_path=output.wstring();
        const bool wide=patch_import(image,"KERNEL32.dll","CreateFileW",reinterpret_cast<void*>(file_w),reinterpret_cast<void**>(&original_w));
        const bool ansi=patch_import(image,"KERNEL32.dll","CreateFileA",reinterpret_cast<void*>(file_a),reinterpret_cast<void**>(&original_a));
        Log::instance().write("local-sim-rules",std::string("private graphics rules hooks wide=")+(wide?"1":"0")+" ansi="+(ansi?"1":"0"));
    } catch (...) {
        Log::instance().write("local-sim-rules","private graphics rules unavailable");
    }
}
}
