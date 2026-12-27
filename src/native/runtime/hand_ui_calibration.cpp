#include "ensure_directory.h"
#include "hand_ui_calibration.h"
#include "window_support.h"
#include "log.h"
#include "hand_panel_interaction.h"
#include "hand_ui_geometry.h"
#include "god_navigation.h"
#include <windows.h>
#include <algorithm>
#include <atomic>
#include <cmath>
#include <fstream>
#include <iomanip>
#include <mutex>
#include <sstream>
#include <vector>

namespace ts3vr {
namespace {
HandUiCalibration state;
std::filesystem::path store_path;
const wchar_t* names[]{L"GLOBAL: HANDR\u00dcCKEN",L"GLOBAL: HANDINNENFL\u00c4CHE",L"SIM: HANDR\u00dcCKEN",L"SIM: HANDINNENFL\u00c4CHE"};
struct Key { DWORD code; bool shift,ctrl; };
std::mutex key_mutex;
std::vector<Key> keys;
std::atomic<bool> editing{false};
bool capture_pending=false;
IDirect3DTexture9* texture=nullptr;IDirect3DTexture9* toolbar_texture=nullptr;unsigned toolbar_revision=~0u;
unsigned painted_revision=~0u;
bool valid(const HandUiAdjustment& a) {
    return std::isfinite(a.x)&&std::isfinite(a.y)&&std::isfinite(a.z)&&
        std::isfinite(a.pitch)&&std::isfinite(a.yaw)&&std::isfinite(a.roll)&&std::isfinite(a.scale)&&
        std::abs(a.x)<=.5f&&std::abs(a.y)<=.5f&&std::abs(a.z)<=.5f&&
        std::abs(a.pitch)<=360&&std::abs(a.yaw)<=360&&std::abs(a.roll)<=360&&a.scale>=.35f&&a.scale<=2.5f;
}
}
bool hand_ui_calibration_read(const std::filesystem::path& path,HandUiCalibration& target) {
    std::ifstream in(path);in.imbue(std::locale::classic());
    std::string header;std::getline(in,header);const bool legacy=header=="TS3VR-HAND-UI 1";const bool version3=header=="TS3VR-HAND-UI 3";if(!legacy && !version3 && header!="TS3VR-HAND-UI 2")return false;
    auto next=target;unsigned id=0;bool seen[4]{};HandUiAdjustment a;
    for(unsigned i=0;i<4;++i) {
        if(!(in>>id>>a.x>>a.y>>a.z>>a.pitch>>a.yaw>>a.roll>>a.scale) || id>=4 || seen[id] || !valid(a))return false;
        if(legacy && (id==0 || id==2)) {const auto e=ui_to_euler(ui_mul({0,0,1,0},ui_euler(a.pitch,a.yaw,a.roll)));a.pitch=e.x;a.yaw=e.y;a.roll=e.z;}
        seen[id]=true;next.surfaces[id]=a;
    }
    next.elements.clear();
    if(!legacy){std::string marker;unsigned count=0;if(!(in>>marker>>count)||marker!="elements"||count>128)return false;
        for(unsigned i=0;i<count;++i){HandUiCalibration::Element e;if(!(in>>e.panel>>e.id>>e.x>>e.y)||e.panel>=4||!e.id||!std::isfinite(e.x)||!std::isfinite(e.y)||std::abs(e.x)>.2f||std::abs(e.y)>.2f||!std::isfinite(e.scale)||e.scale<.4f||e.scale>2.5f)return false;
            if(version3 && (!(in>>e.scale)||!std::isfinite(e.scale)||e.scale<.4f||e.scale>2.5f))return false;
            for(const auto& old:next.elements)if(old.id==e.id && old.panel==e.panel)return false;next.elements.push_back(e);}}
    if(version3){std::string marker;if(!(in>>marker>>next.skin_tone)||marker!="skin"||!std::isfinite(next.skin_tone)||next.skin_tone<0||next.skin_tone>1)return false;}
    std::string trailing;if(in>>trailing)return false;
    if(legacy)next.status=L"Alte Datei: gespeicherte Lage unver\u00e4ndert \u00fcbernommen";
    target=next;++target.revision;return true;
}
bool hand_ui_calibration_save(const std::filesystem::path& path,const HandUiCalibration& value) {
    for(const auto& a:value.surfaces)if(!valid(a))return false;
    if(value.elements.size()>128||!std::isfinite(value.skin_tone)||value.skin_tone<0||value.skin_tone>1)return false;
    for(const auto& e:value.elements)if(e.panel>=4||!e.id||!std::isfinite(e.x)||!std::isfinite(e.y)||std::abs(e.x)>.2f||std::abs(e.y)>.2f||!std::isfinite(e.scale)||e.scale<.4f||e.scale>2.5f)return false;
    std::error_code ec;ts3vr::ensure_directory(path.parent_path(),ec);if(ec)return false;
    auto temp=path;temp+=L".tmp";
    {std::ofstream out(temp,std::ios::trunc);out.imbue(std::locale::classic());out<<"TS3VR-HAND-UI 3\n"<<std::setprecision(8);
    for(unsigned i=0;i<4;++i){const auto& a=value.surfaces[i];out<<i<<' '<<a.x<<' '<<a.y<<' '<<a.z<<' '<<a.pitch<<' '<<a.yaw<<' '<<a.roll<<' '<<a.scale<<'\n';}
    out<<"elements "<<value.elements.size()<<'\n';
    for(const auto& e:value.elements)out<<e.panel<<' '<<e.id<<' '<<e.x<<' '<<e.y<<' '<<e.scale<<'\n';
    out<<"skin "<<value.skin_tone<<'\n';
    out.flush();if(!out)return false;}
    // Keep the last saved calibration recoverable; invalid input never replaces it.
    auto backup=path;backup+=L".bak";
    if(std::filesystem::exists(path))return ReplaceFileW(path.c_str(),temp.c_str(),backup.c_str(),0,nullptr,nullptr)!=0;
    return MoveFileExW(temp.c_str(),path.c_str(),MOVEFILE_WRITE_THROUGH)!=0;
}
const HandUiCalibration& hand_ui_calibration_tick() {
    static bool initialized=false;
    if(!initialized) {
        initialized=true;wchar_t file[32768]{};
        if(GetEnvironmentVariableW(L"TS3VR_HAND_UI_CALIBRATION_FILE",file,32768))store_path=file;
        else store_path=Log::instance().path().parent_path().parent_path().parent_path().parent_path()/L"config"/L"hand-ui-calibration.local.txt";
        // The global slot's factory reference is centered on the stock metacarpals.
        // An existing personal calibration always supplies its own complete transform.
        state.surfaces[0].z=.05f;state.surfaces[0].roll=-30.f;
        hand_ui_calibration_read(store_path,state);
        wchar_t rays[8]{};state.debug_rays=GetEnvironmentVariableW(L"TS3VR_HAND_UI_RAYS",rays,8)&&rays[0]==L'1';
        Log::instance().write("hand-ui-calibration","anatomical OpenXR grip basis; store="+store_path.string());
    }
    static ULONGLONG checked=0;static std::filesystem::file_time_type stamp{};
    const auto now=GetTickCount64();
    if(now-checked>=500) {
        checked=now;std::error_code ec;const auto updated=std::filesystem::last_write_time(store_path,ec);
        if(!ec && updated!=stamp){stamp=updated;if(hand_ui_calibration_read(store_path,state))state.status=L"Gespeicherte Lage geladen";}
    }
    static bool held=false;
    DWORD pid=0;
    GetWindowThreadProcessId(GetForegroundWindow(),&pid);
    bool pressed=pid==GetCurrentProcessId() && (GetAsyncKeyState(VK_F4)&0x8000)!=0;
    if(pressed&&!held)god_navigation_reset_requested=true;
    held=pressed;
    return state;
}
IDirect3DTexture9* hand_ui_calibration_texture(IDirect3DDevice9* device) { return nullptr; 
}
void hand_ui_calibration_release(){if(toolbar_texture)toolbar_texture->Release();toolbar_texture=nullptr;toolbar_revision=~0u;if(texture)texture->Release();texture=nullptr;painted_revision=~0u;}

HandUiCalibration& hand_ui_calibration_edit(){return state;}
HandUiCalibration::Element& hand_ui_calibration_element(unsigned panel,uint32_t id){
    for(auto& e:state.elements)if(e.panel==panel && e.id==id)return e;
    state.elements.push_back({panel,id,0,0});return state.elements.back();
}
void hand_ui_calibration_mirror(bool copy_only){
    const unsigned source=state.selected,target=source^2;auto a=state.surfaces[source];
    if(!copy_only){a.x=-a.x;const auto& panels=hand_panels();const auto b=hand_ui_surface_basis(panels[source].valid?panels[source].hand:(source<2?0:1),source),t=hand_ui_surface_basis(panels[target].valid?panels[target].hand:(target<2?0:1),target);
        const UiQuat qb{b[0],b[1],b[2],b[3]},qt{t[0],t[1],t[2],t[3]};
        // Mirror physical grip-local rotation and the panel's X axis together:
        // M R M preserves handedness and readable text (no UV reflection).
        const auto e=ui_to_euler(ui_mul(ui_inverse(qt),ui_mirror_x(ui_mul(qb,ui_euler(a.pitch,a.yaw,a.roll)))));
        a.pitch=e.x;a.yaw=e.y;a.roll=e.z;}
    state.surfaces[target]=a;state.status=copy_only?L"Gegenfl\u00e4che: Werte kopiert; Enter speichert":L"Gegenfl\u00e4che gespiegelt; Enter speichert";++state.revision;
}
void hand_ui_calibration_action(unsigned action){
    if(!state.active)return;
    if(action<=3)state.recenter_requested=true;
    if(action==0){state.elements.erase(std::remove_if(state.elements.begin(),state.elements.end(),[](const auto& e){return e.panel==state.selected;}),state.elements.end());state.selected_element=0;state.status=L"Layout der Auswahl zur\u00fcckgesetzt; Lage erhalten";}
    else if(action==1||action==2){state.layout_slot=(state.layout_slot+(action==1?2:1))%3;
        auto path=store_path;path+=L".layout"+std::to_wstring(state.layout_slot+1);auto saved=state;
        if(hand_ui_calibration_read(path,saved)){state.elements=saved.elements;state.status=L"Layout geladen; Handlage und Haut unver\u00e4ndert";}
        else state.status=L"Leerer Layoutplatz; Sichern legt ihn an";
        state.selected_element=0;
    }else if(action==3){auto path=store_path;path+=L".layout"+std::to_wstring(state.layout_slot+1);
        const bool saved=!store_path.empty()&&hand_ui_calibration_save(path,state)&&hand_ui_calibration_save(store_path,state);
        state.status=saved?L"Layout und aktuelle Kalibrierung gesichert; .bak erhalten":L"Speichern fehlgeschlagen; Live-Layout erhalten";
    }else if(action==4||action==5){state.skin_tone=std::clamp(state.skin_tone+(action==4?-.05f:.05f),0.f,1.f);state.status=L"God-Haut manuell eingestellt; Sichern \u00fcbernimmt";}
    ++state.revision;
}
IDirect3DTexture9* hand_ui_calibration_toolbar_texture(IDirect3DDevice9* device){ return nullptr; 
}
void hand_ui_calibration_background_key(DWORD code){  
}
bool hand_ui_calibration_take_capture(){const bool result=capture_pending;capture_pending=false;return result;}
}
