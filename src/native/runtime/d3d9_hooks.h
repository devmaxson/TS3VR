#pragma once

#include <cstdint>
#include <filesystem>
#include <string>

struct IDirect3D9;
struct IDirect3DDevice9;
struct IDirect3DSurface9;

namespace ts3vr {
bool controller_input_requested() noexcept;
unsigned stock_frontend_preferred_hand();
struct OpenXREyeRenderView;
struct OpenXRInputSurface;
bool render_frontend_room(IDirect3DDevice9*,const OpenXREyeRenderView*,OpenXRInputSurface&,IDirect3DSurface9**);
bool capture_frontend_eyes(const std::filesystem::path&,const std::wstring&);
bool suppress_playflow_backbuffer();
bool get_playflow_input_surface(OpenXRInputSurface&);
void frontend_room_submitted();
void release_frontend_room();
void suspend_frontend_room();
bool frontend_loading_available();
void frontend_world_frame_submitted();

void stop_private_texture_policy();
using Direct3DFactory = IDirect3D9* (__stdcall*)(unsigned);
bool install_d3d9_hooks();
Direct3DFactory install_application_local_d3d9(Direct3DFactory backend, IDirect3D9* first);
void arm_stock_input_diagnostic(unsigned flag);
uint32_t stock_text_entry_field(uint32_t modal = 0);
bool stock_town_editor_input_active();
bool stock_flow_input_active();
bool stock_lesson_map_active();
bool stock_lesson_options_active();
bool stock_cas_editor_input_active();
bool stock_cas_hover_target(uint32_t surface,float x,float y);
// Optional decision trace only: reuse the existing current World-to-LOCAL
// mapping and read its scale; no Stock query or input mutation.
void stock_world_input_diagnostic_space(float wx,float wy,float wz,
    float& scale,float& lx,float& ly,float& lz);

}  // namespace ts3vr
