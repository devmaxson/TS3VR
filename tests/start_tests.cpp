#include "start_report.h"
#include "../src/native/runtime/player_stats.h"
#include "../src/native/runtime/frontend_theme.h"
#include "start_profile.h"
#include <d3d9.h>

#include <filesystem>
#include <fstream>
#include <iostream>
#include <stdexcept>
#include <string>

namespace fs = std::filesystem;
using namespace ts3vr;
namespace {
void require(bool ok, const char* message) {
    if (!ok) throw std::runtime_error(message);
}
void test_pack_selection() {
    // All retail EP/SP masks. This validates the stock loading palette choice,
    // not the content, worlds, or save compatibility of a particular pack.
    constexpr std::string_view order[]={"Base","EP1","SP1","EP2","SP2","EP3","SP3","EP4",
        "SP4","EP5","SP5","EP6","SP6","SP7","EP7","EP8","SP8","EP9","EP10","SP9","EP11"};
    static_assert(std::size(order)==std::size(frontend_themes));
    constexpr unsigned combinations=1u<<(std::size(order)-1);
    for(unsigned subset=0;subset<combinations;++subset) {
        unsigned newest=0;
        for(auto bits=subset;bits;bits>>=1)++newest;
        const auto& theme=frontend_theme_for_mask(1u|(subset<<1));
        require(theme.code==order[newest] && &theme==&frontend_theme_for_code(order[newest]),"pack combination");
    }
    require(frontend_theme_for_mask(0).code=="Base","no valid mask");
    std::cout<<"PASS: "<<combinations<<" pack combinations for loading themes + empty fallback\n";
}
std::string read(const fs::path& path) {
    std::ifstream input(path,std::ios::binary);
    return {std::istreambuf_iterator<char>(input),{}};
}
void test_profile(const fs::path& dir) {
    using namespace ts3vr::startup;
    for (const auto& entry : {std::pair{L"ts3vr_runtime.dll","missing-runtime"},
                              std::pair{L"d3d9_dxvk.dll","missing-dxvk"},
                              std::pair{L"openxr_loader.dll","missing-xr-loader"},
                              std::pair{L"wineopenxr.dll","missing-xr-relay"}}) {
        const auto missing=missing_component(dir);
        require(missing && std::string(missing)==entry.second,"missing component diagnosis");
        std::ofstream(dir/entry.first) << "file presence only";
    }
    require(!missing_component(dir),"complete paths");
    for (const auto name:{L"ts3vr_runtime.dll",L"d3d9_dxvk.dll",L"openxr_loader.dll",L"wineopenxr.dll"})
        fs::remove(dir/name);
    auto flag=L"TS3VR_STEREO_WORLD_REPLAY";
    SetEnvironmentVariableW(flag,nullptr);
    SetEnvironmentVariableW(L"TS3VR_TEST_SENTINEL",nullptr);
    SetEnvironmentVariableW(L"TS3VR_RUN_DIR",nullptr);
    const auto config=dir/L"Start.ini";
    std::ofstream(config) << "[Profile]\nTS3VR_TEST_SENTINEL=1\nTS3VR_RUN_DIR=bad\n";
    {
        Defaults defaults;
        require(!apply_profile(config,defaults),"truncated preset");
        require(!GetEnvironmentVariableW(L"TS3VR_RUN_DIR",nullptr,0),"diagnostics enabled via preset");
    }
    require(!GetEnvironmentVariableW(L"TS3VR_TEST_SENTINEL",nullptr,0),"failed preset persisted");
    const auto complete=dir/L"Complete.ini";
    std::ofstream(complete) << "[Profile]\nTS3VR_STEREO_WORLD_REPLAY=1\n";
    {
        Defaults d;
        require(apply_profile(complete,d),"valid preset");
#ifdef TS3VR_PLAYER_BUILD
        for(const auto key:{L"TS3VR_STOCK_SCENE_TRAVERSAL_EYE",L"TS3VR_STOCK_HMD_LOD_AUTHORITY",
                            L"TS3VR_STOCK_HMD_CENTER_CUTAWAY",L"TS3VR_STOCK_HMD_CAMERA_VISIBILITY",
                            L"TS3VR_STOCK_HMD_VIEW_ADMISSION"}){
            wchar_t value[2]{};
            require(GetEnvironmentVariableW(key,value,2)==1&&value[0]==L'1',"validated world settings missing from player");
        }
#endif
    }
    require(!GetEnvironmentVariableW(flag,nullptr,0),"failed startup left stereo enabled");
    SetEnvironmentVariableW(flag,L"0");
    { Defaults d; require(!apply_profile(complete,d),"overwrote explicit environment"); }
    wchar_t actual[2]{};
    require(GetEnvironmentVariableW(flag,actual,2)==1 && actual[0]==L'0',"existing override lost");
    fs::remove(config);
    fs::remove(complete);
    std::cout << "PASS: four component checks, incomplete preset, rollback and overrides\n";
}
}
int wmain(int argc, wchar_t** argv) {
    try {
        // Run only from a fixture containing renamed copies of this test binary.
        if (argc==3 && !wcscmp(argv[1],L"--flat")) {
            const auto bin=fs::absolute(argv[0]).parent_path();
            const auto dir=fs::temp_directory_path()/("ts3vr-flat-"+std::to_string(GetCurrentProcessId())+"-"+std::to_string(GetTickCount64()));
            require(fs::create_directory(dir),"unique fixture");
            require(SetEnvironmentVariableW(L"TS3VR_RUN_DIR",dir.c_str())!=0,"fixture path");
            auto proxy=LoadLibraryExW((bin/L"d3d9.dll").c_str(),nullptr,LOAD_LIBRARY_SEARCH_DLL_LOAD_DIR|LOAD_LIBRARY_SEARCH_SYSTEM32);
            require(proxy!=nullptr,"proxy");
            wchar_t path[MAX_PATH]{};
            require(GetModuleFileNameW(proxy,path,MAX_PATH)!=0 && fs::equivalent(path,bin/L"d3d9.dll"),"wrong proxy module");
            auto create=reinterpret_cast<IDirect3D9* (WINAPI*)(UINT)>(GetProcAddress(proxy,"Direct3DCreate9"));
            require(create!=nullptr,"factory");
            // A loader may return a thunk. Verify the proxy's actual outcome
            // from its report and the two returned D3D9 objects below.
            for (int i=0;i<2;++i) {
                auto api=create(D3D_SDK_VERSION);
                require(api!=nullptr,"stock D3D9 factory failed");
                api->Release();
            }
            require(!GetModuleHandleW(L"ts3vr_runtime.dll"),"unexpected VR runtime");
            require(!GetEnvironmentVariableW(L"TS3VR_TEST_SENTINEL",nullptr,0),"profile leaked");
            const auto report=read(dir/L"Logs"/L"startup.log");
            require(report.find("mode=windows-d3d9")!=std::string::npos,"missing stock mode");
            require(report.find(fs::path(argv[2]).string())!=std::string::npos,"wrong reason");
            require(report.find("mode=windows-d3d9")==report.rfind("mode=windows-d3d9"),"startup repeated");
            require(report.find(":\\")==std::string::npos && report.find("Users")==std::string::npos,"path in report");
            require(FreeLibrary(proxy)!=0,"proxy unload");
            fs::remove(dir/L"Logs"/L"startup.log");
            fs::remove(dir/L"Logs"/L"performance.log");
            fs::remove(dir/L"Logs"/L"TS3VR-Support.txt");
            fs::remove(dir/L"Logs");
            fs::remove(dir);
            std::cout<<"PASS: two Windows D3D9 factories, no VR or profile activation\n";
            return 0;
        }
        require(!current_game_supported(),"test binary should never be recognized as the game");
        const auto dir = fs::temp_directory_path()/("ts3vr-report-"+std::to_string(GetCurrentProcessId())+"-"+std::to_string(GetTickCount64()));
        require(fs::create_directory(dir),"unique fixture");
        test_pack_selection();
        test_profile(dir);
        auto log=dir/L"startup.log", previous=dir/L"startup.previous.log";
        {
            StartReport first;
            first.open(dir);
            first.write("begin");
            for (int i=0;i<2000;++i) first.write("startup-test-only");
            require(fs::file_size(log)<=StartReport::limit,"cap");
            StartReport concurrent;
            concurrent.open(dir);
            concurrent.write("wrong-run");
            require(!fs::exists(previous),"live writer must be preserved");
            StartReport inaccessible;
            inaccessible.open(log); // regular file: should never throw
            inaccessible.write("ignored");
        }
        {
            StartReport second;
            second.open(dir);
            second.write("second");
            auto original=read(previous);
            require(original.find("begin")!=std::string::npos && original.find("wrong-run")==std::string::npos,"previous");
            require(read(log).find("second")!=std::string::npos,"new start");
        }
        {
            StartReport third;
            third.open(dir);
            require(read(previous).find("second")!=std::string::npos,"rollover");
        }
        auto history=dir/L"history.log", incidents=dir/L"interruptions.log";
        require(read(history).find("begin")!=std::string::npos && read(history).find("second")!=std::string::npos,"history");
        require(!fs::exists(incidents),"ordinary unload reported as interruption");
        require(read(log).find("module-detached")!=std::string::npos,"missing detach marker");
        // Simulate a truncated last session, including a partial final line.
        const auto interrupted=read(log);
        for(unsigned n=0;n<75;++n) {
            {
                std::ofstream out(log,std::ios::binary|std::ios::trunc);
                out<<interrupted.substr(0,interrupted.find("module-detached"))<<"+577ms interrupted-"<<n<<"\r\n";
                while(out.tellp()<StartReport::limit-32)out<<"+600ms next-stage\r\n";
            }
            StartReport recovered;
            recovered.open(dir);
            recovered.write("started-again");
            require(read(incidents).find("[no-detach-observed]")!=std::string::npos,"interrupted evidence");
        }
        require(read(incidents).find("interrupted-74")!=std::string::npos,"newest interrupted session");
        require(read(history).find("interrupted-74")!=std::string::npos,"newest history");
        require(read(dir/L"history.previous.log").find("begin")!=std::string::npos,"history rotation");
        require(read(dir/L"interruptions.previous.log").find("[no-detach-observed]")!=std::string::npos,"interruptions rotation");
        for(auto path:{history,dir/L"history.previous.log",incidents,dir/L"interruptions.previous.log"}) {
            const bool incident=path.filename().wstring().find(L"interruptions")==0;
            require(fs::file_size(path)<=(incident?StartReport::interruption_limit:StartReport::history_limit),"bounded history");
            fs::remove(path);
        }
        {
            using namespace ts3vr::player_stats;
            SceneMarker marker;
            require(marker.change(Section::Hub,0)&&!marker.change(Section::Town,1000)&&
                marker.change(Section::Town,1000000)&&!marker.change(Section::Town,3000000)&&
                !marker.change(Section(101),4000000),"scene markers are bounded");
            Window stats;
            char line[180]{};
            require(!stats.tick(Section::Hub,100,false,line),"no initial interval");
            for(unsigned n=1;n<=3000;n++) {
                require(stats.tick(Section::Hub,100+10000ULL*n,false,line)==(n==3000),"30-second cadence");
            }
            require(std::string(line).find("scene=hub n=3000 ms=30000 avg_us=10000")!=std::string::npos,"interval average");
            require(!stats.tick(Section::Sim,31000000,false,line),"exclude transition");
            require(!stats.tick(Section::Sim,33010000,true,line),"short sample");
            require(stats.tick(Section::Pet,44000000,false,line),"flush on transition");
            require(std::string(line).find("scene=sim n=1 ms=2010")!=std::string::npos &&
                    std::string(line).find("gt20=1 gt50=1 present_errors=1")!=std::string::npos,"stall counters");
            StartReport test; test.open(dir);test.write(line);
            require(read(dir/L"performance.log").find("perf scene=sim")!=std::string::npos,"separate timing");
            require(read(log).find("perf scene")==std::string::npos,"protect startup");
            auto summary=dir/L"TS3VR-Support.txt";
            test.write("adapter-device=456");
            test.write("scene=sim");
            test.write("scene=SensitiveUser");
            test.write("ui=entry-panels");
            test.write("ui=lesson-motion");
            test.write("ui=lesson SensitiveUser");
            test.write("first-world-stereo");
            test.write("world-pipeline traversal=1 lod=1 cutaway=1 visibility=1 admission=1");
            test.write("world-pipeline traversal=1 lod=1 cutaway=1 visibility=1 admission=0 private");
            test.write("exe-sha256=12345678");
            test.write("game=TS3W.exe\r\nSensitiveUser");
            test.write("load-error=54 X:\\Example\\SensitiveUser");
            test.write("perf scene=sim n=2 ms=3000 avg_us=24 max_us=29 gt20=0 gt50=0 present_errors=0 private");
            auto snapshot=read(summary);
            require(snapshot.find("ms ui=entry-panels")!=std::string::npos &&
                    snapshot.find("ms ui=lesson-motion")!=std::string::npos,"allow public UI milestones only");
            require(snapshot.find("world-pipeline traversal=1 lod=1 cutaway=1 visibility=1 admission=1")!=std::string::npos,"world pipeline receipt");
            require(snapshot.find("[previous-session-detached]")!=std::string::npos && snapshot.find("ms scene=sim")!=std::string::npos,"normal restart and early scene");
            require(snapshot.find("[previous-session-no-detach-observed]")!=std::string::npos,"missing interruption");
            require(snapshot.find("adapter-device=456")!=std::string::npos && snapshot.find("first-world-stereo")!=std::string::npos,"missing player events");
            for(auto forbidden:{"SensitiveUser","UTC=","exe-sha256=","interrupted-","private",":\\"})
                require(snapshot.find(forbidden)==std::string::npos,"private input retained");
            for(int n=0;n<6000;++n)test.write(line);
            test.write("present-error=-123");
            snapshot=read(summary);
            require(snapshot.size()<=StartReport::support_limit && snapshot.rfind("TS3VR Support v1\r\n",0)==0 &&
                snapshot.find("adapter-device=456")!=std::string::npos && snapshot.find("perf scene=sim")!=std::string::npos &&
                snapshot.find("present-error=-123")!=std::string::npos,"bounded player report");
            if(argc==2) {
                std::cout<<"REPORT-BEGIN\n"<<snapshot.substr(0,snapshot.find("\n",snapshot.find("perf scene=sim"))+1)<<"REPORT-END\n";
            }
            std::ofstream(summary,std::ios::trunc)<<"unrelated";
            test.write("no-headset");
            require(read(summary)=="unrelated","unrelated file modified");
            fs::remove(summary);
            std::cout<<"PASS: automatic support without setup, allowlist, recovery, rollover and unrelated file\n";
            require(fs::file_size(dir/L"performance.log")<=524288&&fs::file_size(dir/L"performance.previous.log")<=524288,"bounded performance");
        }
        for(auto name:{L"performance.log",L"performance.previous.log",L"history.log"})fs::remove(dir/name);
        fs::remove(previous);
        fs::remove(log);
        fs::remove(dir);
        if (argc==2) {
            const auto checked=inspect_game_build(argv[1]);
            std::cout<<"profile="<<(checked.profile?checked.profile:checked.reason)<<'\n';
            require(checked.profile!=nullptr,"expected a verified installation");
        }
        std::cout<<"PASS: unsupported process, cap, writer isolation, unwritable path, clean and interrupted rotation\n";
        return 0;
    } catch (const std::exception& e) {
        std::cerr<<e.what()<<'\n';
        return 1;
    }
}
