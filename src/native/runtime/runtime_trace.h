#pragma once
#include <windows.h>
#include <evntrace.h>
#include <evntprov.h>
#include <cstddef>
#include <cstdio>
#include <cstring>
#include <string>
#include <vector>
#pragma comment(lib,"advapi32.lib")
namespace ts3vr::runtime_trace {
constexpr GUID vendor{0xcbf3adcd,0x42b1,0x4c38,{0x93,0x0b,0x91,0x98,0x0a,0xf2,0x01,0xf6}};
inline TRACEHANDLE handle{};
inline std::vector<unsigned char> buffer;
inline bool attempted{};
inline HANDLE finishWindow{},worker{};
inline void report(const wchar_t* path,const char* key,ULONG result) noexcept {
#ifdef TS3VR_TRACE_PROBE
    fprintf(stderr,"%s=%lu\n",key,result);
#endif
    FILE* file{};
    if(!path||_wfopen_s(&file,path,L"ab")||!file)return;
    fprintf(file,"%s=%lu\n",key,result);fclose(file);
}
inline wchar_t logPath[2048]{};
inline void stop() noexcept {
    if(worker){SetEvent(finishWindow);WaitForSingleObject(worker,INFINITE);CloseHandle(worker);worker=nullptr;}
    if(finishWindow){CloseHandle(finishWindow);finishWindow=nullptr;}
    if(!handle)return;
    auto* p=reinterpret_cast<EVENT_TRACE_PROPERTIES*>(buffer.data());
    auto status=ControlTraceW(handle,nullptr,p,EVENT_TRACE_CONTROL_STOP);
    report(logPath,"stop",status);report(logPath,"eventsLost",p->EventsLost);
    handle=0;
}
inline bool start(const wchar_t* directory,const GUID& provider) noexcept {
    if(attempted)return handle!=0;
    attempted=true;
    try {
        const std::wstring dir=directory, name=L"TS3VR-VDXR-"+std::to_wstring(GetCurrentProcessId());
        const std::wstring path=dir+L"\\runtime-private.etl";
        const std::wstring log=dir+L"\\runtime-events-status.txt";
        if(log.size()>=std::size(logPath))return false;
        wcscpy_s(logPath,log.c_str());
        if(GetFileAttributesW(path.c_str())!=INVALID_FILE_ATTRIBUTES)return false;
        const size_t bytes=sizeof(EVENT_TRACE_PROPERTIES)+2*(1024+1024);
        if(path.size()>=1024)return false;
        buffer.resize(bytes);
        auto* p=reinterpret_cast<EVENT_TRACE_PROPERTIES*>(buffer.data());
        p->Wnode.BufferSize=static_cast<ULONG>(bytes);
        p->Wnode.Flags=WNODE_FLAG_TRACED_GUID;
        p->Wnode.ClientContext=1;
        p->BufferSize=64;p->MinimumBuffers=2;p->MaximumBuffers=8;p->FlushTimer=2;
        p->LogFileMode=EVENT_TRACE_PRIVATE_LOGGER_MODE|EVENT_TRACE_PRIVATE_IN_PROC|EVENT_TRACE_FILE_MODE_SEQUENTIAL;
        p->LoggerNameOffset=sizeof(*p);p->LogFileNameOffset=p->LoggerNameOffset+2048;
        memcpy(buffer.data()+p->LogFileNameOffset,path.c_str(),(path.size()+1)*sizeof(wchar_t));
        auto status=StartTraceW(&handle,name.c_str(),p);
        report(logPath,"start",status);
        if(status){handle=0;return false;}
        const char names[]="App_Statistics\0OVR_EndFrame\0xrEndFrame\0BeginFrame_Signal\0OVR_AswStatus\0OVR_EndFrame_Async\0";
        alignas(8) unsigned char storage[offsetof(EVENT_FILTER_EVENT_NAME,Names)+sizeof(names)-1]{};
        auto* f=reinterpret_cast<EVENT_FILTER_EVENT_NAME*>(storage);
        f->FilterIn=TRUE;f->Level=TRACE_LEVEL_VERBOSE;f->NameCount=6;
        memcpy(f->Names,names,sizeof(names)-1);
        EVENT_FILTER_DESCRIPTOR desc{reinterpret_cast<ULONGLONG>(f),sizeof(storage),EVENT_FILTER_TYPE_EVENT_NAME};
        ENABLE_TRACE_PARAMETERS params{};params.Version=ENABLE_TRACE_PARAMETERS_VERSION_2;
        params.EnableFilterDesc=&desc;params.FilterDescCount=1;
        status=EnableTraceEx2(handle,&provider,EVENT_CONTROL_CODE_ENABLE_PROVIDER,TRACE_LEVEL_VERBOSE,0,0,0,&params);
        if(status==ERROR_INVALID_PARAMETER){status=EnableTraceEx2(handle,&provider,EVENT_CONTROL_CODE_ENABLE_PROVIDER,TRACE_LEVEL_VERBOSE,0,0,0,nullptr);report(logPath,"withoutEventFilter",status);}
        report(logPath,"enable",status);
        if(status){stop();return false;}
        return true;
    }catch(...){stop();return false;}
}
inline void start_vdxr() noexcept {
    wchar_t flag[2]{}, directory[2048]{};
    if(DWORD(0)!=1 || flag[0]!=L'1' ||
       !GetModuleHandleW(L"virtualdesktop-openxr-32.dll"))return;
    auto n=DWORD(0);
    if(!n || n>=std::size(directory) || attempted || !start(directory,vendor))return;
    finishWindow=CreateEventW(nullptr,TRUE,FALSE,nullptr);
    if(finishWindow)worker=CreateThread(nullptr,0,[](LPVOID)->DWORD {
        // Private sessions on this Windows build reject TraceLogging name filters.
        // Sample three seconds out of thirty. Full native frame recording continues between windows.
        for(;;){
            if(WaitForSingleObject(finishWindow,3000)!=WAIT_TIMEOUT)break;
            if(EnableTraceEx2(handle,&vendor,EVENT_CONTROL_CODE_DISABLE_PROVIDER,0,0,0,0,nullptr)!=ERROR_SUCCESS)break;
            if(WaitForSingleObject(finishWindow,27000)!=WAIT_TIMEOUT)break;
            if(EnableTraceEx2(handle,&vendor,EVENT_CONTROL_CODE_ENABLE_PROVIDER,TRACE_LEVEL_VERBOSE,0,0,0,nullptr)!=ERROR_SUCCESS)break;
        }
        EnableTraceEx2(handle,&vendor,EVENT_CONTROL_CODE_DISABLE_PROVIDER,0,0,0,0,nullptr);
        return 0;
    },nullptr,0,nullptr);
    if(!worker)stop();
}
}


