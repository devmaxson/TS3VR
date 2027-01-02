#pragma once
#include <cstdint>
#include <string>
#include <utility>
#include <algorithm>

namespace ts3vr {
// Only splice text we can recognise on the current bubble. The bridge and the
// native caption can advance on different frames. Unknown or modded versions
// still get the localised action, without a stale paragraph or mouse prompt.
struct LessonRange {
    uint32_t key;
    uint16_t step, lead, start, count;
};
// Proofread only identified captions from the game, before appending
// the translated controls. Never rewrite a player's custom text or
// treat word hyphens, suffixes or a price as sentence separators.
inline std::wstring lesson_prose(uint32_t key,std::wstring text) {
    const auto replace=[&](const std::wstring& part,const wchar_t* replacement){
        const auto pos=text.find(part);
        if(pos!=std::wstring::npos)text.replace(pos,part.size(),replacement);
    };
    switch(key){
    case 0x1fe58045u:case 0x2e44dab5u:replace(L" – your",L"! Your");break;
    case 0xdf98d7bcu:case 0x08d4b709u:replace(L" – váš",L"! Váš");break;
    case 0xa7abae1au:case 0x658b83c5u:replace(L" – din",L"! Din");break;
    case 0xac38fd68u:replace(L" - sie",L". Sie");break;
    case 0x080853dfu:case 0xf2e4e1dfu:replace(L" - ο",L"! Ο");break;
    case 0xad096477u:replace(L" – Lépj",L"! Lépj");break;
    case 0x7411f18cu:replace(L" – persze",L". Persze");break;
    case 0x6052a5dcu:case 0x9273ff5eu:replace(L" – simmen",L"! Simmen");break;
    case 0x3ff72147u:case 0x25110706u:replace(L" — Twój",L"! Twój");break;
    case 0xd3e6810au:replace(L" – o",L"! O");break;
    case 0xd2a6cbdfu:replace(L" - она",L". Она");break;
    case 0x3809df2eu:replace(L" - значит",L", значит");break;
    case 0xb14f19a8u:replace(L" - панель",L"! Панель");break;
    case 0x9342fad3u:replace(L" - все",L", всё");break;
    case 0x8693ab93u:case 0x5362a71au:replace(L"Mira esto - tu",L"¡Mira esto! Tu");break;
    case 0x606190a5u:case 0xfe073bf9u:replace(L" – din",L"! Din");break;
    case 0xda30a080u:replace(L"-Aunque eso,",L"Pero eso");replace(L"-¿",L"¿");break;
    case 0xa0525cbbu:replace(L"zulernen",L"zu lernen");break;
    case 0x51c0ebbbu:replace(L"entrain de",L"en train de");break;
    case 0xcb8cc3c1u:replace(L"foglakozik",L"foglalkozik");break;
    case 0xd2ae271eu:replace(L"什嗎",L"什麼嗎");break;
    case 0xd48ba679u:replace(L"že mi ho pomůžete",L"že ho Simíkovi pomůžete");break;
    case 0xc5c2d98bu:replace(L"Siinä olevat kuvakkeet",L"Kuvakkeet");replace(L"mitä hän",L"mitä simisi");break;
    case 0x3c61c79au:replace(L"się zajmuje",L"zajmuje się Twój Sim");break;
    case 0x051a0d1bu:replace(L"está haciendo.",L"está haciendo tu Sim.");break;
    case 0x1c1169b6u:replace(L"Versprichst deinem",L"Versprichst du deinem");break;
    case 0x995131acu:replace(L"Sima oznacza",L"Sima, oznacza");break;
    case 0x78014232u:replace(L"Ca y",L"Ça y");break;
    case 0x87545a80u:replace(L"알아 봅시다",L"알아봅시다");break;
    case 0xf7d1ce13u:replace(L"이루어 지도록",L"이루어지도록");break;
    case 0x252d705bu:replace(L"bei  Die",L"bei Die");break;
    case 0xe95e58cfu:replace(L"den Einen Stock höher/tiefer-Buttons",L"den Pfeilen für die Stockwerke");break;
    case 0x93c99d76u:replace(L"mit dem Live-Modus-Button zurück in den",L"wieder in den");break;
    case 0x300b67f6u:replace(L"Zufriedenheit auf Lebenszeit-Punkte",L"Punkte für Zufriedenheit auf Lebenszeit");break;
    case 0xfb254647u:replace(L"dem Wand-Button",L"der Taste für die Wände");break;
    case 0xb745607bu:if(!text.empty() && text.back()!=L'.')text+=L'.';break;
    }
    return text;
}
// Keep the description with the map gesture and the question with the
// portrait. Only separate a recognised game prefix, never the translated
// action string itself.
inline std::wstring lesson_map_sections(const std::wstring& caption,const std::wstring& tags){
    const auto gap=caption.find(L"\n\n");
    if(gap==std::wstring::npos)return tags+L"~"+caption;
    auto stop=caption.find_last_of(L".\u3002",gap);
    if(stop==std::wstring::npos)return tags+L"~"+caption;
    auto question=caption.find_first_not_of(L" \t\r\n",stop+1);
    auto second=question<gap?caption.substr(question,gap-question)+L" ":std::wstring{};
    return caption.substr(0,stop+1)+L"\n"+tags+L"~"+second+caption.substr(gap+2);
}
inline std::wstring contextual_lesson(unsigned step, const std::wstring& original,
                                     const std::wstring& action, bool seat_choice=false) {
    // A translated suffix completes the original return-to-live sentence.
    // Unknown captions get the stand-alone button hint, never a sentence fragment.
    const auto split=step==21?action.find(L'~'):std::wstring::npos;
    if(original.empty())return step?action.substr(0,split):original;
    // Base and updated captions across 21 localisations. Entries contain a whitespace-insensitive identifier
    // and character ranges only. The player's game supplies the actual text.
    // Step 4 keeps the lead only in languages where it does not promise
    // vertical tilt. The other locales include a corrected lead in the hint.
    static constexpr LessonRange ranges[]{
        {0x00c8209fu,16,24,0,0},
        {0x01171c05u,15,38,97,32},
        {0x011c9e01u,15,22,80,19},
        {0x01680bf4u,9,21,0,0},
        {0x027bd2b7u,13,55,153,51},
        {0x027c87beu,8,17,0,0},
        {0x04e06149u,5,22,0,0},
        {0x0502b2abu,5,41,0,0},
        {0x051a0d1bu,10,0,91,32},
        {0x05a10d4cu,16,50,0,0},
        {0x05b3f43fu,13,21,137,55},
        {0x063a9061u,13,31,101,96},
        {0x068761f3u,17,25,0,0},
        {0x0687ed7eu,6,64,0,0},
        {0x080853dfu,6,111,0,0},
        {0x080b8effu,9,26,0,0},
        {0x08d4b709u,6,96,0,0},
        {0x08dc619cu,12,158,0,0},
        {0x09206d02u,17,28,0,0},
        {0x0987d76fu,16,59,0,0},
        {0x09cab6cfu,13,0,75,71},
        {0x0a954158u,13,36,100,104},
        {0x0aae3111u,15,37,85,31},
        {0x0c58587eu,21,75,0,0},
        {0x0cf867adu,11,186,107,79},
        {0x0dc87f4eu,9,24,0,0},
        {0x0e06c4a3u,21,62,0,0},
        {0x0f8d191du,4,0,0,0},
        {0x0fbb3fe1u,9,33,0,0},
        {0x106ca0f9u,6,77,0,0},
        {0x10e286b0u,7,71,0,0},
        {0x10e9de2bu,12,189,0,0},
        {0x10f0df77u,17,20,0,0},
        {0x110f2120u,21,48,0,0},
        {0x113fbbb9u,9,29,0,0},
        {0x11af8a17u,8,30,0,0},
        {0x125348e2u,13,43,111,99},
        {0x13861ef3u,21,87,0,0},
        {0x13b619b6u,17,23,0,0},
        {0x14806aa0u,13,46,115,93},
        {0x14b3b709u,12,202,0,0},
        {0x1525a0c2u,9,21,0,0},
        {0x1525d4c4u,8,18,0,0},
        {0x158bd9b3u,13,0,57,72},
        {0x15ce5e10u,9,18,0,0},
        {0x16c69079u,11,62,32,30},
        {0x17635382u,13,42,118,121},
        {0x17a79362u,9,26,0,0},
        {0x17b68a51u,15,32,91,41},
        {0x17d339a6u,7,95,0,0},
        {0x1872ba7du,7,81,0,0},
        {0x18a02570u,15,19,40,11},
        {0x19230b32u,21,67,0,0},
        {0x19d6fbdbu,13,35,122,100},
        {0x1b1dec96u,11,179,97,82},
        {0x1b4f3787u,6,70,0,0},
        {0x1bc3066bu,17,21,0,0},
        {0x1bf3f317u,11,177,100,77},
        {0x1c1169b6u,7,123,0,0},
        {0x1cc44f04u,7,60,0,0},
        {0x1d6d69deu,10,0,104,37},
        {0x1dfcc482u,17,21,0,0},
        {0x1f142149u,12,197,0,0},
        {0x1fcf8fcau,3,91,0,0},
        {0x1fe58045u,6,110,0,0},
        {0x203320cbu,15,31,85,34},
        {0x22040bdeu,7,90,0,0},
        {0x220b7f32u,15,43,109,37},
        {0x22c3cf0fu,9,32,0,0},
        {0x23b3d842u,15,43,101,57},
        {0x241f82e8u,4,0,0,0},
        {0x244f5477u,7,82,0,0},
        {0x248dabefu,13,26,151,75},
        {0x25110706u,6,88,0,0},
        {0x25995e0du,12,168,0,0},
        {0x25cb4f48u,5,42,0,0},
        {0x26d7cfbcu,11,186,104,82},
        {0x2840abe5u,6,47,0,0},
        {0x286efd95u,9,28,0,0},
        {0x29f6e588u,11,195,103,92},
        {0x2c309ee9u,10,0,84,26},
        {0x2cb22182u,16,54,0,0},
        {0x2e44dab5u,6,63,0,0},
        {0x2e63e194u,6,101,0,0},
        {0x2f65560du,5,39,0,0},
        {0x2f70e0fbu,3,114,0,0},
        {0x322f4232u,10,0,32,15},
        {0x328b3874u,6,71,0,0},
        {0x3291046fu,5,27,0,0},
        {0x32bedbcdu,11,198,110,88},
        {0x3325105fu,8,34,0,0},
        {0x33a8a885u,15,41,84,34},
        {0x352c83fau,16,47,0,0},
        {0x35e44c0cu,9,37,0,0},
        {0x370f1f3fu,16,45,0,0},
        {0x3809df2eu,7,90,0,0},
        {0x3a98e4e9u,16,39,0,0},
        {0x3b60afefu,6,140,0,0},
        {0x3baecd7cu,5,13,0,0},
        {0x3c61c79au,10,0,83,29},
        {0x3c8fd6ecu,9,22,0,0},
        {0x3e9e6091u,17,17,0,0},
        {0x3eb36ad4u,9,23,0,0},
        {0x3ed6d403u,9,25,0,0},
        {0x3efd2183u,13,0,58,85},
        {0x3ff72147u,6,108,0,0},
        {0x4092e321u,12,70,0,0},
        {0x41c5a841u,6,122,0,0},
        {0x424f39f3u,15,33,70,33},
        {0x433423dcu,12,206,0,0},
        {0x43495b02u,7,68,0,0},
        {0x43ad3a7cu,6,113,0,0},
        {0x43cfa66du,4,0,0,0},
        {0x440e67b5u,4,0,0,0},
        {0x442a7781u,12,106,0,0},
        {0x4470f0fbu,11,203,118,85},
        {0x458623deu,16,29,0,0},
        {0x45cf41b6u,17,14,0,0},
        {0x462f36b8u,11,188,109,79},
        {0x48faa26fu,5,31,0,0},
        {0x491b447au,5,43,0,0},
        {0x4a16b519u,21,65,0,0},
        {0x4a1fbb58u,12,96,0,0},
        {0x4a63ed73u,8,20,0,0},
        {0x4ab2ac6bu,21,65,0,0},
        {0x4b6ebf86u,21,92,0,0},
        {0x4bf0d44bu,13,0,79,71},
        {0x4cf4582au,11,236,148,88},
        {0x4d8ec806u,9,8,0,0},
        {0x503261a5u,12,176,0,0},
        {0x5116ddf9u,13,0,85,68},
        {0x516cb939u,10,0,69,35},
        {0x51c0ebbbu,10,0,83,49},
        {0x5362a71au,6,68,0,0},
        {0x536582feu,13,0,76,78},
        {0x53d92fceu,11,180,97,83},
        {0x54adb914u,17,25,0,0},
        {0x577a4c96u,8,9,0,0},
        {0x584cc726u,6,122,0,0},
        {0x58e91b57u,13,0,25,34},
        {0x59fe89d9u,17,22,0,0},
        {0x5b53d3e9u,21,77,0,0},
        {0x5b5daad8u,3,134,0,0},
        {0x5dd6c6e3u,9,8,0,0},
        {0x5e5041bau,9,29,0,0},
        {0x5ef9e47bu,8,30,0,0},
        {0x5f50e28eu,12,163,0,0},
        {0x5f804562u,6,43,0,0},
        {0x600286d6u,5,25,0,0},
        {0x6052a5dcu,6,135,0,0},
        {0x606190a5u,6,121,0,0},
        {0x60ad36b3u,10,0,86,31},
        {0x60c71a43u,3,153,0,0},
        {0x62c9ef57u,16,53,0,0},
        {0x64425c12u,13,0,69,74},
        {0x64ca53c8u,15,16,49,21},
        {0x64f72002u,13,0,66,68},
        {0x6584074eu,8,27,0,0},
        {0x658b83c5u,6,108,0,0},
        {0x65c00bc5u,10,0,90,38},
        {0x65cc124du,13,47,158,57},
        {0x66844eeeu,6,103,0,0},
        {0x66f3af7eu,7,57,0,0},
        {0x67b6174fu,9,25,0,0},
        {0x6a9484dcu,4,0,0,0},
        {0x6b405221u,9,34,0,0},
        {0x6bdfeba9u,17,36,0,0},
        {0x6e547126u,4,0,0,0},
        {0x6eadbb5du,13,0,74,85},
        {0x6efa840cu,8,31,0,0},
        {0x6f4a5872u,6,81,0,0},
        {0x6f91908bu,13,0,54,22},
        {0x71966e99u,7,102,0,0},
        {0x71f5a51bu,3,111,0,0},
        {0x7293bf63u,9,35,0,0},
        {0x732b1563u,5,30,0,0},
        {0x736209ccu,13,41,103,89},
        {0x749c3cf6u,11,158,91,67},
        {0x7521b473u,17,12,0,0},
        {0x7522adc2u,12,180,0,0},
        {0x75a479f3u,21,24,0,0},
        {0x7680e881u,11,188,109,79},
        {0x7796b6c0u,5,24,0,0},
        {0x77d9967au,21,74,0,0},
        {0x78a509cfu,6,103,0,0},
        {0x7ad1e3d7u,5,51,0,0},
        {0x7af80a59u,7,82,0,0},
        {0x7b49accbu,3,115,0,0},
        {0x7b4d33d0u,16,48,0,0},
        {0x7b8dfa8au,11,181,106,75},
        {0x7bb5f498u,7,25,0,0},
        {0x7bc5e635u,4,0,0,0},
        {0x7e6a41c0u,16,43,0,0},
        {0x7ea1bde3u,9,31,0,0},
        {0x7fc0fad4u,9,35,0,0},
        {0x7fd26edbu,21,23,0,0},
        {0x8070e04au,3,108,0,0},
        {0x81466a14u,12,217,0,0},
        {0x8200e87bu,9,24,0,0},
        {0x82734ef0u,3,110,0,0},
        {0x82d774f0u,3,133,0,0},
        {0x82e0bdbcu,3,148,0,0},
        {0x83e41cc6u,4,0,0,0},
        {0x851c5c9fu,9,32,0,0},
        {0x86899311u,5,23,0,0},
        {0x8693ab93u,6,119,0,0},
        {0x870191f8u,3,113,0,0},
        {0x87545a80u,4,19,0,0},
        {0x877a36a1u,15,34,79,40},
        {0x888ab266u,5,38,0,0},
        {0x8a640ec3u,6,140,0,0},
        {0x8af4bf01u,7,60,0,0},
        {0x8b109096u,13,23,90,28},
        {0x8c2ed8a3u,9,23,0,0},
        {0x8c7e1830u,21,64,0,0},
        {0x8d7cd51bu,15,42,98,48},
        {0x8e5bbad1u,9,23,0,0},
        {0x8ef7c8f6u,3,128,0,0},
        {0x8f1c232au,16,21,0,0},
        {0x8fda2580u,8,42,0,0},
        {0x8fef272bu,12,212,0,0},
        {0x921330fcu,21,28,0,0},
        {0x9273ff5eu,6,65,0,0},
        {0x9275430au,11,97,48,49},
        {0x9342fad3u,16,41,0,0},
        {0x9393bd6fu,8,41,0,0},
        {0x93961a67u,6,106,0,0},
        {0x93c99d76u,21,85,0,0},
        {0x94af95efu,21,51,0,0},
        {0x98023736u,7,39,0,0},
        {0x9812d963u,9,37,0,0},
        {0x995131acu,7,85,0,0},
        {0x995858e9u,10,0,30,26},
        {0x9979e5d6u,11,232,145,87},
        {0x9a45c76au,11,170,90,80},
        {0x9b2998b5u,5,56,0,0},
        {0x9bbd5f6du,10,0,39,26},
        {0x9c95eba7u,17,37,0,0},
        {0x9cea7f25u,17,20,0,0},
        {0x9ed6a0ebu,3,124,0,0},
        {0x9f7afff7u,13,0,52,81},
        {0x9fdacc14u,13,0,79,77},
        {0xa042c5a0u,7,103,0,0},
        {0xa0525cbbu,13,0,88,86},
        {0xa0bc1117u,10,0,90,38},
        {0xa27d40f0u,6,122,0,0},
        {0xa452edc3u,4,0,0,0},
        {0xa7811763u,9,17,0,0},
        {0xa7abae1au,6,122,0,0},
        {0xa82f969cu,6,57,0,0},
        {0xa8cbfd08u,12,197,0,0},
        {0xa8dbf5cdu,12,171,0,0},
        {0xa90a3b01u,21,77,0,0},
        {0xa98596f3u,3,58,0,0},
        {0xaa105323u,10,0,83,51},
        {0xac38fd68u,11,214,124,90},
        {0xac7d3be4u,10,0,81,33},
        {0xad39270cu,10,0,83,35},
        {0xad3c85aeu,8,36,0,0},
        {0xad7fc2c0u,15,35,81,30},
        {0xada1ef92u,16,59,0,0},
        {0xadd51462u,15,31,82,38},
        {0xae097783u,3,124,0,0},
        {0xae4f77a2u,21,80,0,0},
        {0xae857124u,9,21,0,0},
        {0xaed1d0dcu,12,164,0,0},
        {0xaf4bd9f9u,8,34,0,0},
        {0xb14f19a8u,15,39,83,45},
        {0xb21de888u,16,49,0,0},
        {0xb36d862fu,13,0,71,62},
        {0xb564ad38u,17,20,0,0},
        {0xb64558e0u,17,10,0,0},
        {0xb745607bu,5,34,0,0},
        {0xb7566f20u,8,33,0,0},
        {0xb76476dcu,11,195,113,82},
        {0xb7ac4a0cu,13,12,36,35},
        {0xb7acf8f6u,9,21,0,0},
        {0xb80e0cb6u,9,14,0,0},
        {0xb8ba6006u,4,35,0,0},
        {0xb9632829u,5,53,0,0},
        {0xb9e69da2u,15,32,92,46},
        {0xbbaa6173u,13,0,58,75},
        {0xbc1841d2u,12,163,0,0},
        {0xbdc20d95u,10,0,83,38},
        {0xbf1e038fu,3,137,0,0},
        {0xc00e9bf5u,9,21,0,0},
        {0xc02a5ac4u,9,31,0,0},
        {0xc1051d12u,5,30,0,0},
        {0xc17d3353u,4,36,0,0},
        {0xc2d12bbbu,13,0,79,89},
        {0xc311a186u,17,28,0,0},
        {0xc43eb92bu,16,48,0,0},
        {0xc459c47au,11,91,52,39},
        {0xc5931e04u,8,23,0,0},
        {0xc5c2d98bu,10,0,81,42},
        {0xc6494c5cu,12,222,0,0},
        {0xc6b370e7u,5,37,0,0},
        {0xc6edaa73u,4,0,0,0},
        {0xc7688041u,21,78,0,0},
        {0xc7c91031u,13,34,101,101},
        {0xc7e6c0a2u,3,130,0,0},
        {0xc8cec6c1u,6,69,0,0},
        {0xc8db1cbcu,13,0,67,66},
        {0xca173995u,11,209,122,87},
        {0xca26b22du,4,61,0,0},
        {0xca61b7ffu,13,51,113,81},
        {0xcb8cc3c1u,10,0,101,41},
        {0xcbb3d0f9u,5,44,0,0},
        {0xcc0904beu,13,44,86,87},
        {0xcc0e10c7u,8,32,0,0},
        {0xcc763480u,13,0,88,119},
        {0xcc9c28c1u,8,34,0,0},
        {0xcdde41bfu,21,63,0,0},
        {0xd0761908u,16,46,0,0},
        {0xd0ab5d42u,9,36,0,0},
        {0xd2a6cbdfu,11,152,54,98},
        {0xd2ae271eu,6,47,0,0},
        {0xd351f7b4u,12,231,0,0},
        {0xd3b71769u,7,61,0,0},
        {0xd3db8a64u,4,0,0,0},
        {0xd3e6810au,6,124,0,0},
        {0xd4690280u,3,126,0,0},
        {0xd47837c5u,13,41,106,99},
        {0xd48ba679u,7,58,0,0},
        {0xd59efdf5u,7,68,0,0},
        {0xd5dc5a94u,13,0,72,62},
        {0xd7470306u,9,33,0,0},
        {0xdabadc76u,17,24,0,0},
        {0xdc051928u,6,72,0,0},
        {0xdc2075f2u,4,0,0,0},
        {0xdd04074au,8,33,0,0},
        {0xdd4eb94au,4,0,0,0},
        {0xdf98d7bcu,6,104,0,0},
        {0xdfcb4332u,5,18,0,0},
        {0xe0009052u,8,27,0,0},
        {0xe0179f36u,13,36,170,68},
        {0xe05f5843u,7,125,0,0},
        {0xe07687e5u,4,50,0,0},
        {0xe1668064u,8,35,0,0},
        {0xe2c6dd12u,10,0,85,37},
        {0xe64c1a64u,9,23,0,0},
        {0xe69de001u,13,0,67,28},
        {0xe87c579fu,21,75,0,0},
        {0xe8c25e43u,15,21,44,20},
        {0xe8ec661bu,12,205,0,0},
        {0xe94ec8f6u,13,31,95,88},
        {0xe99206a0u,10,0,100,41},
        {0xe9a2479cu,9,28,0,0},
        {0xea14f456u,3,61,0,0},
        {0xea6c73fdu,17,24,0,0},
        {0xeabcba7au,13,41,101,102},
        {0xebea6e6bu,4,36,0,0},
        {0xec1bdf3au,9,26,0,0},
        {0xefb5ac7eu,13,14,68,30},
        {0xefc1a082u,3,51,0,0},
        {0xf119c287u,15,22,80,19},
        {0xf131cff3u,10,0,82,47},
        {0xf2a3e7bfu,3,123,0,0},
        {0xf2e4e1dfu,6,115,0,0},
        {0xf35381ffu,8,42,0,0},
        {0xf3562748u,16,39,0,0},
        {0xf700ae80u,16,46,0,0},
        {0xf73a6361u,4,0,0,0},
        {0xf7462c58u,6,150,0,0},
        {0xf7d1ce13u,7,40,0,0},
        {0xf8542c18u,15,40,86,35},
        {0xf8712a08u,9,26,0,0},
        {0xf8cfe5f3u,4,55,0,0},
        {0xf96d557fu,6,141,0,0},
        {0xf97285bbu,17,21,0,0},
        {0xfa0148e1u,15,38,89,36},
        {0xfa8f9ad7u,16,53,0,0},
        {0xfc510ffeu,15,30,103,46},
        {0xfe073bf9u,6,65,0,0},
        {0xfe8b4681u,16,44,0,0},
        {0xfed0d241u,17,20,0,0},
        {0xff20b5b8u,10,0,95,33},
    };
    const auto space=[](wchar_t ch){return ch<=32||ch==0xa0||ch==0x3000||ch==0x202f;};
    uint32_t key=2166136261u;
    for(wchar_t ch:original)if(!space(ch))key=(key^uint32_t(ch))*16777619u;
    if(!step||action.empty())return lesson_prose(key,original);
    // Keep the entire explanation of floors and walls. Moodlets live in
    // the drawer and do not spontaneously pop up in the VR interface.
    if(step==19)return lesson_prose(key,original)+L"\n\n"+action;
    // The VR Sim pages open on demand. The desktop's "now hidden" lead
    // describes an event that need not have occurred. Older packages start
    // with an anaphoric device choice and still need their stock antecedent.
    if(step==15 && !seat_choice && action.compare(0,2,L"[[")!=0)return action;
    auto* end=ranges+sizeof(ranges)/sizeof(*ranges);
    const auto* r=std::lower_bound(ranges,end,key,[](const LessonRange& a,uint32_t k){return a.key<k;});
    if(r==end||r->key!=key||r->step!=step)return action.substr(0,split);
    const auto slice=[&](unsigned start,unsigned count){
        std::wstring text;
        unsigned n=0;
        bool blank=false;
        for(wchar_t c:original){
            if(n>=start+count)break;
            if(space(c)){blank=!text.empty();continue;}
            if(n++<start)continue;
            if(blank)text+=L' ';
            text+=c;blank=false;
        }
        return text;
    };
    // Restore only the applicable sentence from a recognized installed
    // caption. Its desktop mouse instructions and hidden-panel assumptions
    // do not apply. Keep the introduction with its own exercise.
    const auto insert_original=[&](size_t pos,unsigned start,unsigned count){
        auto sentence=lesson_prose(key,slice(start,count));
        if(sentence.empty())return action;
        if(sentence.back()!=L'。' && sentence.back()!=L'！' && sentence.back()!=L'？')
            sentence+=L' ';
        return action.substr(0,pos)+sentence+action.substr(pos);
    };
    if(step==5 && std::count(action.begin(),action.end(),L'~')==2)
        return insert_original(action.rfind(L'~')+1,0,r->lead);
    if(step==11){
        const auto boundary=action.find(L'~');
        return boundary==std::wstring::npos?action:insert_original(boundary+1,r->start,r->count);
    }
    if(step==15 && seat_choice){
        // Earlier packages supplied the whole selection hint on one page.
        return action.find(L'~')==std::wstring::npos?action:insert_original(0,r->start,r->count);
    }
    if(step==10)return lesson_prose(key,slice(r->start,r->count))+L"\n\n"+action;
    auto lead=lesson_prose(key,slice(0,r->lead));
    if(!lead.empty()){
        if(step!=4 && step!=5 && step!=15 && step!=16 && step!=21)lead+=L"\n\n";
        else if(lead.back()!=L'。' && lead.back()!=L'！' && lead.back()!=L'？')lead+=L' ';
    }
    if(split!=std::wstring::npos){
        if(!lead.empty() && lead.back()==L' ' && lead.size()>1 &&
           (lead[lead.size()-2]==0xff0c || lead[lead.size()-2]==0x3001))lead.pop_back();
        return lead+action.substr(split+1);
    }
    lead+=action;
    if(step!=15 && r->count)lead+=L"\n\n"+lesson_prose(key,slice(r->start,r->count));
    return lead;
}
// Choose one localized alternative without disturbing paragraph boundaries.
// The return-to-live lesson varies by the palm carrying the controls.
// Other lessons vary by controller input.
inline std::wstring lesson_variant_text(std::wstring text,bool alternative) {
    const auto a=text.find(L"[[");
    if(a==std::wstring::npos)return text;
    const auto b=text.find(L'|',a+2),c=text.find(L"]]",a+2);
    if(b==std::wstring::npos||c==std::wstring::npos||c<=b)return text;
    return text.substr(0,a)+(alternative?text.substr(b+1,c-b-1):text.substr(a+2,b-a-2))+text.substr(c+2);
}
inline std::wstring lesson_device_text(std::wstring text,unsigned profile) {
    return lesson_variant_text(std::move(text),profile==3);
}
} // namespace ts3vr
