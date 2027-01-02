#pragma once

#include <d3d9.h>
#include <array>
#include <cstdint>
#include <algorithm>

namespace ts3vr {

struct TextKeyboardKey {
    unsigned column, row, columns;
    wchar_t normal, upper;
    const wchar_t* label = nullptr;
};

inline constexpr uint32_t kTextKeyboardFirst = 0x54534B00;
// Catch empty inter-key space without treating it as a key or a focus loss.
inline constexpr uint32_t kTextKeyboardGap = kTextKeyboardFirst+255u;
inline constexpr unsigned kTextKeyboardColumns = 12;
inline constexpr unsigned kTextKeyboardRows = 5;
inline constexpr std::array kTextKeyboardKeys{
    TextKeyboardKey{0,0,1,L'1',L'1'}, TextKeyboardKey{1,0,1,L'2',L'2'},
    TextKeyboardKey{2,0,1,L'3',L'3'}, TextKeyboardKey{3,0,1,L'4',L'4'},
    TextKeyboardKey{4,0,1,L'5',L'5'}, TextKeyboardKey{5,0,1,L'6',L'6'},
    TextKeyboardKey{6,0,1,L'7',L'7'}, TextKeyboardKey{7,0,1,L'8',L'8'},
    TextKeyboardKey{8,0,1,L'9',L'9'}, TextKeyboardKey{9,0,1,L'0',L'0'},
    TextKeyboardKey{10,0,2,L'\b',L'\b',L"\u232B"},
    TextKeyboardKey{0,1,1,L'q',L'Q'}, TextKeyboardKey{1,1,1,L'w',L'W'},
    TextKeyboardKey{2,1,1,L'e',L'E'}, TextKeyboardKey{3,1,1,L'r',L'R'},
    TextKeyboardKey{4,1,1,L't',L'T'}, TextKeyboardKey{5,1,1,L'z',L'Z'},
    TextKeyboardKey{6,1,1,L'u',L'U'}, TextKeyboardKey{7,1,1,L'i',L'I'},
    TextKeyboardKey{8,1,1,L'o',L'O'}, TextKeyboardKey{9,1,1,L'p',L'P'},
    TextKeyboardKey{10,1,1,L'\u00fc',L'\u00dc'}, TextKeyboardKey{11,1,1,L'-',L'-'},
    TextKeyboardKey{0,2,1,L'a',L'A'}, TextKeyboardKey{1,2,1,L's',L'S'},
    TextKeyboardKey{2,2,1,L'd',L'D'}, TextKeyboardKey{3,2,1,L'f',L'F'},
    TextKeyboardKey{4,2,1,L'g',L'G'}, TextKeyboardKey{5,2,1,L'h',L'H'},
    TextKeyboardKey{6,2,1,L'j',L'J'}, TextKeyboardKey{7,2,1,L'k',L'K'},
    TextKeyboardKey{8,2,1,L'l',L'L'}, TextKeyboardKey{9,2,1,L'\u00f6',L'\u00d6'},
    TextKeyboardKey{10,2,1,L'\u00e4',L'\u00c4'}, TextKeyboardKey{11,2,1,L'_',L'_'},
    TextKeyboardKey{0,3,2,0,0,L"\u21E7"},
    TextKeyboardKey{2,3,1,L'y',L'Y'}, TextKeyboardKey{3,3,1,L'x',L'X'},
    TextKeyboardKey{4,3,1,L'c',L'C'}, TextKeyboardKey{5,3,1,L'v',L'V'},
    TextKeyboardKey{6,3,1,L'b',L'B'}, TextKeyboardKey{7,3,1,L'n',L'N'},
    TextKeyboardKey{8,3,1,L'm',L'M'}, TextKeyboardKey{9,3,1,L'\u00df',L'\u00df'},
    TextKeyboardKey{10,3,1,L'.',L'.'}, TextKeyboardKey{11,3,1,L',',L','},
    TextKeyboardKey{4,4,4,L' ',L' ',L"\u2423"},
    TextKeyboardKey{2,4,1,L'-',L'_'}, TextKeyboardKey{3,4,1,L'=',L'+'},
    TextKeyboardKey{8,4,1,L'`',L'~'}, TextKeyboardKey{9,4,1,L'<',L'>'},
};

// The compact shape, hit rectangles and control IDs are shared across
// all text fields. Layout changes affect the two printable layers only.
using TextKeyboardLayout=std::array<TextKeyboardKey,kTextKeyboardKeys.size()>;
inline unsigned keyboard_scan(const TextKeyboardKey& k){
    switch(k.row){
    case 0:return k.column<10?2+k.column:0;
    case 1:return 0x10+k.column;
    case 2:return k.column==11?0x2b:0x1e+k.column;
    case 3:return k.column>=2?0x2c+k.column-2:0;
    case 4:return k.column==2?0x0c:k.column==3?0x0d:k.column==8?0x29:k.column==9?0x56:0;
    }
    return 0;
}
inline TextKeyboardLayout keyboard_fallback(LANGID language) {
    auto keys=kTextKeyboardKeys;
    auto row=[&](unsigned r,const wchar_t* low,const wchar_t* high){
        for(auto& k:keys)if(k.row==r && keyboard_scan(k)){
            k.normal=*low++;k.upper=*high++;
        }
    };
    row(0,L"1234567890",L"!@#$%^&*()");
    row(1,L"qwertyuiop[]",L"QWERTYUIOP{}");
    row(2,L"asdfghjkl;'\\",L"ASDFGHJKL:\"|");
    row(3,L"zxcvbnm,./",L"ZXCVBNM<>?");
    const auto primary=PRIMARYLANGID(language);
    if(primary==LANG_GERMAN || primary==LANG_CZECH || primary==LANG_HUNGARIAN ||
       primary==LANG_SLOVAK || language==0x100c || language==0x0810) {
        row(1,L"qwertzuiopü+",L"QWERTZUIOPÜ*");
        row(2,L"asdfghjklöä#",L"ASDFGHJKLÖÄ'");
        row(3,L"yxcvbnm,.-",L"YXCVBNM;:_");
        if(primary==LANG_GERMAN){
            row(0,L"1234567890",L"!\"§$%&/()=");
            keys[47].normal=L'ß';keys[47].upper=L'?';
        }
    }else if(language==0x040c || language==0x080c){
        row(0,L"&é\"'(-è_çà",L"1234567890");
        row(1,L"azertyuiop^$",L"AZERTYUIOP¨£");
        row(2,L"qsdfghjklmù*",L"QSDFGHJKLM%µ");
        row(3,L"wxcvbn,;:!",L"WXCVBN?./§");
    }else if(primary==LANG_RUSSIAN){
        row(1,L"йцукенгшщзхъ",L"ЙЦУКЕНГШЩЗХЪ");
        row(2,L"фывапролджэ\\",L"ФЫВАПРОЛДЖЭ/");
        row(3,L"ячсмитьбю.",L"ЯЧСМИТЬБЮ,");
        keys[49].normal=L'ё';keys[49].upper=L'Ё';
    }
    return keys;
}
inline TextKeyboardLayout keyboard_layout(HKL layout,LANGID fallback) {
    auto keys=keyboard_fallback(layout?LOWORD(reinterpret_cast<ULONG_PTR>(layout)):fallback);
    if(!layout)return keys;
    for(auto& k:keys){
        const unsigned scan=keyboard_scan(k);
        if(!scan)continue;
        const auto vk=MapVirtualKeyExW(scan,MAPVK_VSC_TO_VK_EX,layout);
        if(!vk)continue;
        for(int shift=0;shift<2;++shift){
            BYTE state[256]{};
            if(shift)state[VK_SHIFT]=0x80;
            wchar_t chars[8]{};
            // Do not change the player's pending dead key or modifier state.
            const int len=ToUnicodeEx(vk,scan,state,chars,8,4,layout);
            if((len==1||len<0) && chars[0]>=32 && chars[0]!=127 &&
               (chars[0]<0xd800 || chars[0]>0xdfff))
                (shift?k.upper:k.normal)=chars[0];
        }
    }
    return keys;
}

inline bool is_text_keyboard_control(uint32_t control) {
    return control >= kTextKeyboardFirst && control - kTextKeyboardFirst < kTextKeyboardKeys.size();
}

// Paired with the standard spatial panel easing. Reversal starts from the
// displayed progress so a quick focus change cannot restart the animation.
struct TextKeyboardVisibility {
    float progress=0.f;
    uint64_t tick=0;
    bool showing=false;

    void update(bool visible, uint64_t now) {
        if(tick){
            const float elapsed=std::min(1.f,float(now-tick)/195.f);
            progress=std::clamp(progress+(showing?elapsed:-elapsed),0.f,1.f);
        }
        tick=now;
        showing=visible;
    }
};

void text_keyboard_hover(uint32_t control,bool held);
void text_keyboard_set_field(uint32_t field);
IDirect3DTexture9* text_keyboard_texture(IDirect3DDevice9* device);
void text_keyboard_release();
bool text_keyboard_press(HWND target, uint32_t control);

} // namespace ts3vr
