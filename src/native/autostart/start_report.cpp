#include "ensure_directory.h"
#include "start_report.h"

#include <shlobj.h>
#include <cstdio>
#include <string_view>
#include <string>

namespace ts3vr {
namespace {
StartReport report;
constexpr char detached[]="module-detached\r\n";

// Never install a process-wide exception handler. A missing trailer can also
// mean a forced exit, machine shutdown or I/O error. Preserve the last stage
// independently of the ordinary history without diagnosing a crash.
struct File {
    HANDLE value;
    ~File() { if(value!=INVALID_HANDLE_VALUE) CloseHandle(value); }
    bool regular(DWORD& size) const {
        BY_HANDLE_FILE_INFORMATION info{};
        if(value==INVALID_HANDLE_VALUE || !GetFileInformationByHandle(value,&info) ||
           (info.dwFileAttributes & (FILE_ATTRIBUTE_DIRECTORY|FILE_ATTRIBUTE_REPARSE_POINT)) ||
           info.nNumberOfLinks!=1 || info.nFileSizeHigh)return false;
        size=info.nFileSizeLow;
        return true;
    }
};
// Support records are created from typed events, never by copying raw logs.
// The local start report may contain additional detail unsuitable for sharing.
constexpr char signature[]="TS3VR Support v1\r\n";
bool number(std::string_view s) {
    return !s.empty() && s.size()<=20 && s.find_first_not_of("0123456789")==s.npos;
}
bool permitted(std::string_view s) {
    for(auto token:{
        "setup=0.2.0.9","setup=0.2.0.10","setup=0.2.0.11","setup=0.2.0.12","setup=0.2.0.13","setup=0.2.0.14","setup=0.2.0.15","setup=0.2.0.16","setup=0.2.0.17","setup=0.2.0.18","setup=0.9.0","setup=0.9.1","game=TS3W.exe","game=TS3.exe","win32-1.67.2.024037",
        "mode=windows-d3d9","mode=vr-factory","present=dxgi.dll","present=dinput8.dll",
        "present=winmm.dll","present=version.dll","present=ddraw.dll","present=TS3Patch.asi",
        "runtime-v2","first-world-stereo","worldinfo-activated","worldinfo-not-ready",
        "no-headset","unknown-executable","unreadable-executable","vr-off-or-no-config",
        "invalid-profile","runtime-not-loaded-or-incompatible","runtime-manifest-unavailable",
        "runtime-init-busy","runtime-profile-mismatch","vr-init-failed","startup-exception",
        "build-check-failed","scripts-unverified","simcore-unverified","gameplay-unverified",
        "missing-runtime","missing-dxvk","missing-xr-loader","missing-xr-relay",
        "missing-control-atlas","missing-hand-mesh","xr-loader-unavailable",
        "xr-instance-unavailable","xr-vulkan-unavailable","vulkan-negotiation-failed",
        "dxvk-factory-unavailable","d3d9-attach-failed","xr-session-created",
        "xr-graphics-attached","xr-graphics-attach-failed","controller-actions-failed",
        "controller-input-off","xr-session-resources-failed"})if(s==token)return true;
    const auto eq=s.find('=');
    if(eq==s.npos)return false;
    const auto key=s.substr(0,eq);
    for(auto k:{"logical-processors","ram-gib","adapter-vendor","adapter-device",
        "eye-width","eye-height","xr-result","xr-begin","xr-system-error","xr-attach-stage","controller-spaces",
        "load-error","dxvk-load-error","startup-product-mask","d3d9-create-device",
        "present-error","hand-material-error","xr-begin-error","xr-end-error","xr-wait-error"})if(key==k) {
        auto n=s.substr(eq+1);
        if(n.substr(0,1)=="-")n.remove_prefix(1);
        return n.size()<=10&&number(n);
    }
    if(key=="grip one"){
        s.remove_prefix(eq+1);
        for(std::string_view field:{" two="," blocked="," moved="," zoom="," pin="}) {
            if(s.empty() || (s.front()!='0' && s.front()!='1'))return false;
            s.remove_prefix(1);
            if(s.substr(0,field.size())!=field)return false;
            s.remove_prefix(field.size());
        }
        return s=="0" || s=="1";
    }
    if(key=="world-pipeline traversal"){
        s.remove_prefix(eq+1);
        for(std::string_view field:{" lod="," cutaway="," visibility="," admission="}) {
            if(s.empty() || (s.front()!='0' && s.front()!='1'))return false;
            s.remove_prefix(1);
            if(s.substr(0,field.size())!=field)return false;
            s.remove_prefix(field.size());
        }
        return s=="0" || s=="1";
    }
    if(key=="ui"){
        for(auto name:{"entry-panels","entry-map","entry-fallback","studio-aim","studio-style",
                       "lesson","lesson-exit","lesson-catalog","lesson-motion"})
            if(s.substr(eq+1)==name)return true;
        return false;
    }
    if(key=="scene") {
        for(auto name:{"hub","loading","playflow","town","lot","sim","pet","world","live","build","buy"})
            if(s.substr(eq+1)==name)return true;
        return false;
    }
    if(key!="perf scene")return false;
    s.remove_prefix(eq+1);
    bool known=false;
    for(auto name:{"hub","loading","playflow","town","lot","sim","pet","world","live","build","buy"})
        if(s.substr(0,s.find(' '))==name)known=true;
    if(!known)return false;
    for(std::string_view field:{" n="," ms="," avg_us="," max_us="," gt20="," gt50="," present_errors="}) {
        if(s.find(' ')==s.npos)return false;
        s.remove_prefix(s.find(' '));
        if(s.substr(0,field.size())!=field)return false;
        s.remove_prefix(field.size());
        if(!number(s.substr(0,s.find(' '))))return false;
    }
    return s.find(' ')==s.npos;
}
// Session files are for players. Never copy raw startup logs, setup history,
// install paths or an earlier game into the active session.
constexpr char session_header[]="TS3VR Session v1\r\n";
bool ours_or_missing(const std::filesystem::path& path) {
    File in{CreateFileW(path.c_str(),GENERIC_READ,FILE_SHARE_READ,nullptr,OPEN_EXISTING,
                        FILE_FLAG_OPEN_REPARSE_POINT,nullptr)};
    if(in.value==INVALID_HANDLE_VALUE)return GetLastError()==ERROR_FILE_NOT_FOUND;
    DWORD length=0,n=0;
    constexpr char prefix[]="TS3VR Session v1\r\n[game ";
    char bytes[sizeof(prefix)-1]{};
    return in.regular(length) && length<=StartReport::support_limit &&
        ReadFile(in.value,bytes,sizeof(bytes),&n,nullptr) && n==sizeof(bytes) &&
        !memcmp(bytes,prefix,sizeof(bytes));
}
HANDLE start_session(const std::filesystem::path& folder,const std::string& context) {
    const auto current=folder/L"TS3VR-Latest.log", prior=folder/L"TS3VR-Previous.log";
    const auto first=std::string(session_header)+context;
    // The exclusive startup writer already owns this launch. Never replace
    // an unrelated file, a link or the log of a process which is still alive.
    if(!ours_or_missing(current))return INVALID_HANDLE_VALUE;
    if(GetFileAttributesW(current.c_str())!=INVALID_FILE_ATTRIBUTES &&
       (!ours_or_missing(prior) || !MoveFileExW(current.c_str(),prior.c_str(),MOVEFILE_REPLACE_EXISTING)))
        return INVALID_HANDLE_VALUE;
    File started{CreateFileW(current.c_str(),GENERIC_READ|GENERIC_WRITE,FILE_SHARE_READ,
                            nullptr,CREATE_NEW,FILE_ATTRIBUTE_NORMAL,nullptr)};
    DWORD written=0;
    if(started.value==INVALID_HANDLE_VALUE ||
       !WriteFile(started.value,first.data(),DWORD(first.size()),&written,nullptr) ||
       written!=first.size())return INVALID_HANDLE_VALUE;
    const auto result=started.value;
    started.value=INVALID_HANDLE_VALUE;
    return result;
}
// Only fixed, allowlisted events arrive here. Stream complete lines as they
// occur so a forced exit does not depend on shutdown or another application.
void session_line(HANDLE file,const std::string& entry,const std::string& context) {
    if(file==INVALID_HANDLE_VALUE)return;
    const auto len=GetFileSize(file,nullptr);
    constexpr DWORD capacity=StartReport::support_limit-DWORD(sizeof(detached)-1);
    if(len>capacity)return;
    DWORD n=0;
    if(len+entry.size()>capacity) {
        const DWORD start=len-capacity/2;
        std::string tail(len-start,'\0');
        if(SetFilePointer(file,start,nullptr,FILE_BEGIN)!=start)return;
        if(!ReadFile(file,tail.data(),DWORD(tail.size()),&n,nullptr) || n!=tail.size()){
            SetFilePointer(file,0,nullptr,FILE_END);
            return;
        }
        const auto cut=tail.find('\n');
        const auto prefix=std::string(session_header)+context+"[continued]\r\n";
        const auto keep=prefix+(cut==tail.npos?std::string{}:tail.substr(cut+1));
        if(SetFilePointer(file,0,nullptr,FILE_BEGIN)!=0 ||
           !WriteFile(file,keep.data(),DWORD(keep.size()),&n,nullptr) || n!=keep.size() ||
           !SetEndOfFile(file))return;
    }
    WriteFile(file,entry.data(),DWORD(entry.size()),&n,nullptr);
}

// A short exclusive append per event or completed sample, never per frame.
// Do not overwrite another file even if it happens to have our report name.
void support(const std::filesystem::path& path,const std::string& entry,const std::string& context) {
    if(path.empty())return;
    File out{CreateFileW(path.c_str(),GENERIC_READ|GENERIC_WRITE,FILE_SHARE_READ,
                         nullptr,OPEN_ALWAYS,FILE_FLAG_OPEN_REPARSE_POINT,nullptr)};
    DWORD len=0,n=0;
    if(!out.regular(len)||len>StartReport::support_limit)return;
    constexpr DWORD count=sizeof(signature)-1;
    char header[count]{};
    if(len && (!ReadFile(out.value,header,count,&n,nullptr)||n!=count||memcmp(header,signature,count)))return;
    std::string record=entry;
    if(len+entry.size()>StartReport::support_limit) {
        // Keep recent complete lines and current system details on long runs.
        DWORD start=len-StartReport::support_limit/2;
        if(SetFilePointer(out.value,start,nullptr,FILE_BEGIN)!=start)return;
        std::string tail(len-start,'\0');
        if(!ReadFile(out.value,tail.data(),DWORD(tail.size()),&n,nullptr)||n!=tail.size())return;
        auto cut=tail.find('\n');
        record=std::string(signature)+"[continued]\r\n"+context+
            (cut==tail.npos?std::string{}:tail.substr(cut+1))+entry;
        if(SetFilePointer(out.value,0,nullptr,FILE_BEGIN)!=0||!SetEndOfFile(out.value))return;
    } else {
        if(!len)record.insert(0,signature);
        if(SetFilePointer(out.value,0,nullptr,FILE_END)!=len)return;
    }
    WriteFile(out.value,record.data(),DWORD(record.size()),&n,nullptr);
}

void append(const std::filesystem::path& path, const std::string& entry, DWORD capacity) {
    // At most two generations per stream. Rotation never splits a session.
    const auto older=path.parent_path()/(path.stem().wstring()+L".previous.log");
    for(int attempt=0;attempt<2;++attempt) {
        {
            File out{CreateFileW(path.c_str(),FILE_APPEND_DATA|FILE_READ_ATTRIBUTES,FILE_SHARE_READ,
                                 nullptr,OPEN_ALWAYS,FILE_FLAG_OPEN_REPARSE_POINT,nullptr)};
            DWORD bytes=0;
            if(!out.regular(bytes))return;
            if(bytes<=capacity && entry.size()<=capacity-bytes) {
                DWORD written=0;
                WriteFile(out.value,entry.data(),DWORD(entry.size()),&written,nullptr);
                return;
            }
        }
        if(attempt || !MoveFileExW(path.c_str(),older.c_str(),MOVEFILE_REPLACE_EXISTING))return;
    }
}
void archive(const std::filesystem::path& previous,const std::filesystem::path& summary) noexcept {
    try {
        File input{CreateFileW(previous.c_str(),GENERIC_READ,FILE_SHARE_READ,nullptr,OPEN_EXISTING,
                               FILE_FLAG_OPEN_REPARSE_POINT,nullptr)};
        DWORD bytes=0,read=0;
        if(!input.regular(bytes) || !bytes || bytes>StartReport::limit)return;
        std::string text(bytes,'\0');
        if(!ReadFile(input.value,text.data(),bytes,&read,nullptr) || read!=bytes)return;
        const auto first=text.find("\n");
        if(first>255 || text.find("ms TS3VR ")>first)return;
        const auto version=text.find(" startup-v3 UTC=");
        const bool ended=bytes>=sizeof(detached)-1 &&
            text.compare(bytes-(sizeof(detached)-1),sizeof(detached)-1,detached)==0;
        const bool uncertain=version<first && !ended;
        text+=uncertain?"\r\n[no-detach-observed]\r\n\r\n":"\r\n";
        const auto folder=previous.parent_path();
        if(ended) support(summary,"[previous-session-detached]\r\n","");
        if(uncertain) support(summary,"[previous-session-no-detach-observed]\r\n","");
        if(uncertain)append(folder/L"interruptions.log",text,StartReport::interruption_limit);
        append(folder/L"history.log",text,StartReport::history_limit);
    } catch (...) {}
}
}
StartReport::~StartReport() {
    if (session_ != INVALID_HANDLE_VALUE) {
        DWORD written=0;
        WriteFile(session_,detached,sizeof(detached)-1,&written,nullptr);
        CloseHandle(session_);
    }
    if (file_ != INVALID_HANDLE_VALUE) {
        DWORD written=0;
        WriteFile(file_,detached,sizeof(detached)-1,&written,nullptr);
        CloseHandle(file_);
    }
}

void StartReport::open(const std::filesystem::path& directory) noexcept {
    try {
        if (directory.empty() || !directory.is_absolute() || file_ != INVALID_HANDLE_VALUE) return;
        std::error_code ec;
        ts3vr::ensure_directory(directory,ec);
        if (ec) return;
        const auto current=directory/L"startup.log", previous=directory/L"startup.previous.log";
        // A live writer does not share delete access. Never rotate its current log.
        const bool moved=MoveFileExW(current.c_str(),previous.c_str(),MOVEFILE_REPLACE_EXISTING)!=FALSE;
        if(!moved && GetLastError()!=ERROR_FILE_NOT_FOUND)return;
        file_=CreateFileW(current.c_str(),GENERIC_WRITE,FILE_SHARE_READ,nullptr,CREATE_NEW,
            FILE_ATTRIBUTE_NORMAL,nullptr);
        if (file_==INVALID_HANDLE_VALUE) return;
        started_=GetTickCount64();
        SYSTEMTIME utc{};
        GetSystemTime(&utc);
        char header[144]{};
        sprintf_s(header,"TS3VR " TS3VR_VERSION " win32 startup-v3 UTC=%04u-%02u-%02uT%02u:%02u:%02uZ",
            utc.wYear,utc.wMonth,utc.wDay,utc.wHour,utc.wMinute,utc.wSecond);
        write(header);
        support_=directory/L"TS3VR-Support.txt";
        if(moved)archive(previous,support_);
        context_="[game " TS3VR_VERSION " win32]\r\n";
        session_=start_session(directory,context_);
        support(support_,context_,"");
        performance_=directory/L"performance.log";
        append(performance_,std::string(header)+"\r\n",512*1024);
    } catch (...) { /* A read-only profile cannot disable gameplay. */ }
}

void StartReport::write(const char* event) noexcept {
    if (file_==INVALID_HANDLE_VALUE || !event) return;
    if (!TryAcquireSRWLockExclusive(&lock_)) return;
    try {
        std::string_view code(event);
        if(code.size()<=180 && permitted(code)) {
            std::string entry="+"+std::to_string(GetTickCount64()-started_)+"ms "+event+"\r\n";
            session_line(session_,entry,context_);
            // The navigation summary belongs only to the per-game file.
            if(code.substr(0,5)=="grip "){ReleaseSRWLockExclusive(&lock_);return;}
            support(support_,entry,context_);
            if(code.substr(0,5)!="perf " && code.substr(0,6)!="scene=" && context_.size()<4096)context_+=entry;
            if(code.substr(0,6)=="scene="||code.substr(0,3)=="ui="){ReleaseSRWLockExclusive(&lock_);return;}
        }
    } catch(...) {}
    if(!performance_.empty() && std::string_view(event).substr(0,5)=="perf ") {
        try {
            char line[256]{};
            if(sprintf_s(line,"+%llums %.180s\r\n",GetTickCount64()-started_,event)>0)
                append(performance_,line,512*1024);
        } catch(...) {}
        ReleaseSRWLockExclusive(&lock_);return;
    }
    constexpr DWORD usable=limit-(sizeof(detached)-1);
    if (bytes_ < usable) {
        char line[256]{};
        const int length=sprintf_s(line,"+%llums %.200s\r\n",GetTickCount64()-started_,event);
        if (length>0 && DWORD(length)<=usable-bytes_) {
            DWORD written=0;
            if (WriteFile(file_,line,DWORD(length),&written,nullptr) && written==DWORD(length)) bytes_+=written;
            else bytes_=limit;
        } else bytes_=limit;
    }
    ReleaseSRWLockExclusive(&lock_);
}

void WINAPI report_event(const char* event) noexcept { report.write(event); }

void begin_start_report() noexcept {
    try {
        wchar_t path[MAX_PATH]{};
        if (SUCCEEDED(SHGetFolderPathW(nullptr,CSIDL_LOCAL_APPDATA,nullptr,SHGFP_TYPE_CURRENT,path)))
            report.open(std::filesystem::path(path)/L"TS3VR"/L"Logs");
        attach_start_sink(report_event);
    } catch (...) {}
}
} // namespace ts3vr
