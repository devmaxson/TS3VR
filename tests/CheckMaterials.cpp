#include "LocalHandMaterial.h"
#include <iostream>

int wmain(int argc, wchar_t** argv){
    using namespace ts3vr::local_material;
    if(argc!=2)return 1;
    auto path=archive(argv[1]);
    auto library=LoadLibraryExW(L"d3dx9_31.dll",nullptr,LOAD_LIBRARY_SEARCH_SYSTEM32);
    if(!library || !GetProcAddress(library,"D3DXCreateTextureFromFileInMemory"))return 2;
    using Info=HRESULT(WINAPI*)(const void*,UINT,void*);
    auto identify=reinterpret_cast<Info>(GetProcAddress(library,"D3DXGetImageInfoFromFileInMemory"));
    if(!identify)return 3;
    Bytes data;
    for(unsigned i=0;i<4;i++){
        const auto& e=materials[i];
        if(!read(path,i,data))return 4;
        unsigned info[16]{};
        if(FAILED(identify(data.data(),static_cast<UINT>(data.size()),info))||!info[0]||!info[1])return 5;
        std::cout<<"OK material "<<i<<" input and output SHA-256, D3DX "<<info[0]<<" x "<<info[1]<<'\n';
        Bytes b(e.packed);
        std::ifstream input(path,std::ios::binary);
        if(!input.seekg(e.offset) || !input.read(reinterpret_cast<char*>(b.data()),e.packed))return 6;
        b[b.size()/2]^=1;
        if(decode(e,b,data)||!data.empty())return 7;
        b.resize(3);
        if(decode(e,b,data)||!data.empty())return 8;
    }
    if(read(path,4,data)||read(path.parent_path(),0,data))return 9;
    std::cout<<"OK rejected altered, truncated, unknown and missing inputs\n";
    return 0;
}
