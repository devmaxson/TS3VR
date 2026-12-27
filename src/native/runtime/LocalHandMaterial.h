#pragma once
#include <windows.h>
#include <bcrypt.h>
#include <array>
#include <vector>
#include <filesystem>
#include <fstream>
#include <cstring>

// The release contains only locations and integrity data for the supported
// package. No texture is ever created on disk by the player or the installer.
namespace ts3vr::local_material {
using Bytes=std::vector<unsigned char>;
struct Entry { unsigned offset, packed, size; const char *input,*decoded; };
inline constexpr Entry materials[]={
    { 45872329, 589780, 699192, "6faccc8e2447d618a484d2a27f527ab91b0da33cbab8b2bb2ab4412ab09093c9",
      "26aaff2b500647cb6177f5d5c5e5da95cccf07750d997133895555b395c4c2ff" },
    { 54221809, 308081, 699180, "5b49004e4bab3f8cc2223462a68dbb35704aeddac5986bd2e77bda494c1769c4",
      "507d5e2697dd4cb5dc07ba79f9e7ddd8db6dfa91a32c62ed9a88146a15f74130" },
    { 50128959, 544485, 699192, "292afcbc7f80ac9b5f24c395ea9d71150aa25bc93d729f846c6a9330205febde",
      "98135b6184f2a978db9303fb3b9018ca0afdade24e2e86e3d5342ffd26ceb670" },
    { 8213031, 4898, 21972, "961387461809ced269c165906129b850dfbfc2c1fee1204870da3dd117599a1f",
      "3818f237460915afbfbf7ae273163f3b294cf992dfa4dbfee3a6f4c4adc92ea7" }
};
inline bool digest(Bytes& data,const char* expected) noexcept {
    BCRYPT_ALG_HANDLE alg=nullptr;
    BCRYPT_HASH_HANDLE hash=nullptr;
    BYTE bytes[32]{};
    bool ok=BCryptOpenAlgorithmProvider(&alg,BCRYPT_SHA256_ALGORITHM,nullptr,0)>=0 &&
        BCryptCreateHash(alg,&hash,nullptr,0,nullptr,0,0)>=0 &&
        BCryptHashData(hash,data.data(),ULONG(data.size()),0)>=0 &&
        BCryptFinishHash(hash,bytes,sizeof(bytes),0)>=0;
    if(hash)BCryptDestroyHash(hash);
    if(alg)BCryptCloseAlgorithmProvider(alg,0);
    if(!ok)return false;
    constexpr char hex[]="0123456789abcdef";
    for(unsigned i=0;i<32;++i)
        if(hex[bytes[i]>>4]!=expected[2*i] || hex[bytes[i]&15]!=expected[2*i+1])return false;
    return true;
}
// Bounded RefPack decoding for these four known entries only. Validate the
// compressed input before decoding, and the result before giving it to D3DX.
inline bool decode(const Entry& e,Bytes& b,Bytes& out) {
    out.clear();
    if(b.size()!=e.packed || b.size()<5 || b[1]!=0xfb ||
        ((b[2]<<16u)|(b[3]<<8u)|unsigned(b[4]))!=e.size || !digest(b,e.input))return false;
    out.reserve(e.size);
    size_t i=5;
    while(i<b.size()){
        unsigned op=b[i++],raw=0,back=0,run=0;
        if(op<128){
            if(i==b.size())return false;
            raw=op&3; run=3+((op>>2)&7); back=1+((op&96)<<3)+b[i++];
        }else if(op<192){
            if(b.size()-i<2)return false;
            raw=b[i]>>6; run=4+(op&63); back=1+((b[i]&63)<<8)+b[i+1];i+=2;
        }else if(op<224){
            if(b.size()-i<3)return false;
            raw=op&3; run=5+((op&12)<<6)+b[i+2]; back=1+((op&16)<<12)+(b[i]<<8)+b[i+1];i+=3;
        }else raw=op<252?4+((op&31)<<2):(op&3);
        if(raw>b.size()-i || raw+run>e.size-out.size())return false;
        for(unsigned j=0;j<raw;++j)out.push_back(b[i++]);
        if(back>out.size())return false;
        for(unsigned j=0;j<run;++j)out.push_back(out[out.size()-back]);
        if(op>=252)break;
    }
    return out.size()==e.size && !std::memcmp(out.data(),"DDS ",4) && digest(out,e.decoded);
}
inline std::filesystem::path archive(const std::filesystem::path& exe){
    return exe.parent_path().parent_path().parent_path()/L"GameData"/L"Shared"/L"Packages"/L"FullBuild2.package";
}
inline bool read(const std::filesystem::path& path,unsigned slot,Bytes& out) noexcept {
    out.clear();
    try {
        if(slot>=std::size(materials))return false;
        const auto& e=materials[slot];
        std::ifstream input(path,std::ios::binary);
        Bytes packed(e.packed);
        if(input.seekg(e.offset) && input.read(reinterpret_cast<char*>(packed.data()),e.packed)
            && decode(e,packed,out))return true;
    } catch(...) {}
    out.clear();
    return false;
}
template<class Device,class Loader,class Texture>
inline unsigned load(Device* device,Loader fn,std::array<Texture**,4> targets) noexcept {
    try {
        wchar_t exe[32768]{};
        const auto n=GetModuleFileNameW(nullptr,exe,DWORD(std::size(exe)));
        if(!n||n>=std::size(exe)||!fn)return 15;
        const auto path=archive(exe);
        Bytes data;
        unsigned errors=0;
        for(unsigned i=0;i<targets.size();++i) {
            if(*targets[i])continue;
            if(!read(path,i,data)||FAILED(fn(device,data.data(),UINT(data.size()),targets[i])))errors|=1u<<i;
        }
        return errors;
    } catch(...) {return 15;}
}
}
