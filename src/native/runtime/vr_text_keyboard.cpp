#include "vr_text_keyboard.h"

#include "d3d9_hooks.h"
#include "stock_sim_name.h"
#include <algorithm>
#include <atomic>

namespace ts3vr {
namespace {
constexpr LONG kTilePixels = 64;
constexpr LONG kWidth = kTextKeyboardColumns * kTilePixels;
constexpr LONG kHeight = kTextKeyboardRows * kTilePixels;
IDirect3DTexture9* keyboard_texture = nullptr;
std::atomic<uint32_t> active_field{0};
std::atomic<bool> shifted{false};
bool texture_shifted = false;

std::atomic<uint32_t> hovered{0}, depressed{0};
std::atomic<bool> held_key{false};
std::atomic<uint64_t> feedback_until{0};
uint32_t drawn_hover=0,drawn_press=0;
void paint_keys(HDC dc, bool use_uppercase,uint32_t hover,uint32_t press) {
    SetBkMode(dc, TRANSPARENT);
    SetTextColor(dc, RGB(18, 59, 90));
    const auto font = CreateFontW(-37, 0, 0, 0, FW_SEMIBOLD, FALSE, FALSE, FALSE,
        DEFAULT_CHARSET, OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS, ANTIALIASED_QUALITY,
        DEFAULT_PITCH, L"Segoe UI Symbol");
    const auto old_font = font ? SelectObject(dc, font) : nullptr;
    const auto normal = CreateSolidBrush(RGB(233, 246, 255));
    const auto selected = CreateSolidBrush(RGB(118, 205, 244));
    const auto focus = CreateSolidBrush(RGB(105,219,252));
    const auto down = CreateSolidBrush(RGB(25,82,168));
    const auto border = CreatePen(PS_SOLID, 2, RGB(56, 121, 164));
    const auto old_pen = SelectObject(dc, border);
    const auto old_brush = SelectObject(dc, normal);
    for (const auto& key : kTextKeyboardKeys) {
        const LONG left = key.column * kTilePixels, top = key.row * kTilePixels;
        RECT box{left + 3, top + 3, left + static_cast<LONG>(key.columns) * kTilePixels - 3, top + kTilePixels - 3};
        const auto id=kTextKeyboardFirst+(&key-kTextKeyboardKeys.data());
        const bool active=id==press;
        if(active)InflateRect(&box,-2,-2);
        SetTextColor(dc,active?RGB(255,255,255):RGB(18,59,90));
        SelectObject(dc,active?down:id==hover?focus:!key.normal && use_uppercase?selected:normal);
        RoundRect(dc, box.left, box.top, box.right, box.bottom, 14, 14);
        const wchar_t typed[]{use_uppercase ? key.upper : key.normal, 0};
        DrawTextW(dc, key.label ? key.label : typed, -1, &box,
            DT_CENTER | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX);
    }
    SelectObject(dc, old_brush);
    SelectObject(dc, old_pen);
    if (old_font) SelectObject(dc, old_font);
    DeleteObject(border);
    DeleteObject(focus);
    DeleteObject(down);
    DeleteObject(selected);
    DeleteObject(normal);
    if (font) DeleteObject(font);
}
}

void text_keyboard_set_field(uint32_t field) {
    if(active_field.exchange(field)!=field){
        shifted=false;hovered=0;depressed=0;held_key=false;feedback_until=0;
    }
}

void text_keyboard_hover(uint32_t control,bool held) {
    hovered=active_field.load() && is_text_keyboard_control(control)?control:0;
    if(!held)held_key=false;
}

void text_keyboard_release() {
    if (keyboard_texture) keyboard_texture->Release();
    keyboard_texture = nullptr;
    text_keyboard_set_field(0);
    shifted.store(false);
}

IDirect3DTexture9* text_keyboard_texture(IDirect3DDevice9* device) {
    const bool use_uppercase = shifted.load();
    const auto hover=hovered.load();
    const auto press=(held_key.load() || GetTickCount64()<feedback_until.load())?depressed.load():0;
    if (keyboard_texture && texture_shifted == use_uppercase && drawn_hover==hover && drawn_press==press)
        return keyboard_texture;

    BITMAPINFO info{};
    info.bmiHeader = {sizeof(BITMAPINFOHEADER), kWidth, -kHeight, 1, 32, BI_RGB};
    void* bits = nullptr;
    const auto bitmap = CreateDIBSection(nullptr, &info, DIB_RGB_COLORS, &bits, nullptr, 0);
    const auto dc = CreateCompatibleDC(nullptr);
    if (!bitmap || !dc) {
        if (bitmap) DeleteObject(bitmap);
        if (dc) DeleteDC(dc);
        return nullptr;
    }
    const auto old_bitmap = SelectObject(dc, bitmap);
    std::fill_n(static_cast<uint32_t*>(bits), kWidth * kHeight, 0u);
    paint_keys(dc, use_uppercase,hover,press);
    GdiFlush();

    if (!keyboard_texture) device->CreateTexture(kWidth, kHeight, 1, 0,
        D3DFMT_A8R8G8B8, D3DPOOL_MANAGED, &keyboard_texture, nullptr);
    D3DLOCKED_RECT locked{};
    const bool uploaded = keyboard_texture && SUCCEEDED(keyboard_texture->LockRect(0, &locked, nullptr, 0));
    if (uploaded) {
        for (LONG y = 0; y < kHeight; ++y) {
            auto* dst = reinterpret_cast<uint32_t*>(static_cast<BYTE*>(locked.pBits) + y * locked.Pitch);
            auto* src = static_cast<uint32_t*>(bits) + y * kWidth;
            for (LONG x = 0; x < kWidth; ++x) dst[x] = src[x] ? src[x] | 0xff000000u : 0;
        }
        keyboard_texture->UnlockRect(0);
        texture_shifted = use_uppercase;drawn_hover=hover;drawn_press=press;
    }
    SelectObject(dc, old_bitmap);
    DeleteObject(bitmap);
    DeleteDC(dc);
    if (!uploaded) {
        if (keyboard_texture) keyboard_texture->Release();
        keyboard_texture = nullptr;
    }
    return keyboard_texture;
}

bool text_keyboard_press(HWND target, uint32_t control) {
    const auto field = active_field.load();
    if (!field || !is_text_keyboard_control(control) || !target ||
        GetWindowThreadProcessId(target, nullptr) != GetCurrentThreadId() ||
        stock_text_entry_field() != field) return false;
    const auto& key = kTextKeyboardKeys[control - kTextKeyboardFirst];
    auto feedback=[&](bool ok){
        if(ok){stock_keyboard_click();depressed=control;held_key=true;feedback_until=GetTickCount64()+155;}
        return ok;
    };
    if (!key.normal) {
        shifted.store(!shifted.load());
        return feedback(true);
    }
    if (key.normal == L'\b') {
        // Stock TextEdit handles editing commands on key-down, while printable
        // characters pass its original character/filename validation.
        const LPARAM scan = LPARAM(MapVirtualKeyW(VK_BACK, MAPVK_VK_TO_VSC) << 16);
        if (!PostMessageW(target, WM_KEYDOWN, VK_BACK, scan | 1)) return false;
        return feedback(PostMessageW(target, WM_KEYUP, VK_BACK, scan | 0xc0000001u) != FALSE);
    }
    return feedback(PostMessageW(target, WM_CHAR, shifted.load() ? key.upper : key.normal, 1) != FALSE);
}

} // namespace ts3vr
