#pragma once
#include <windows.h>
#include <d3d9.h>
#include <d3d9on12.h>
namespace ts3vr {
inline bool install_window_support() { return false; }
inline bool window_support_active() { return false; }
inline bool window_support_window(HWND window) { return false; }
inline bool window_support_cursor(HWND window, float x, float y, bool notify) { return false; }
inline bool window_support_mouse(HWND window, DWORD flag, int wheel = 0) { return false; }
inline bool window_support_key(HWND window, WORD key) { return false; }
using BackgroundD3D9Factory=IDirect3D9*(WINAPI*)(UINT,D3D9ON12_ARGS*,UINT);
inline IDirect3D9* window_support_create_factory(UINT sdk,D3D9ON12_ARGS args,BackgroundD3D9Factory factory) { return nullptr; }
inline void window_support_shutdown_tick() {  }
// Explicit window shutdown only, after neutral readback and accepted Stock
// no-save quit dispatch. Do not query a retiring World camera.
inline bool window_support_stopping() { return false; }
}
