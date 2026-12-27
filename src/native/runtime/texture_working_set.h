#pragma once
#include <algorithm>
#include <array>
#include <cstdint>
#include <cstring>

namespace texture_working_set {
constexpr unsigned MiB=1024u*1024u;
constexpr unsigned maximum=160u*MiB;
// Each slot holds numerical keys and byte counts. It never owns game resources.
struct Entry {std::array<uint32_t,4> key{};uint64_t last{},counted{};};
struct Period {uint64_t id{};unsigned bytes{};};
class History {
    std::array<Entry,4096> keys{};
    std::array<Period,4> periods{};
public:
    void observe(const uint32_t* key,unsigned bytes,uint64_t epoch){
        if(!bytes || !epoch)return;
        uint32_t hash=2166136261u;
        for(unsigned i=0;i<4;++i)hash=(hash^key[i])*16777619u;
        auto& e=keys[(hash^(hash>>16))&(keys.size()-1)];
        if(!e.last || std::memcmp(e.key.data(),key,sizeof(e.key)) || epoch-e.last>=periods.size()){
            std::memcpy(e.key.data(),key,sizeof(e.key));e.last=epoch;e.counted=0;return;
        }
        e.last=epoch;
        if(e.counted==epoch)return;
        e.counted=epoch;
        auto& p=periods[epoch%periods.size()];
        if(p.id!=epoch)p={epoch,0};
        p.bytes+=std::min(bytes,maximum-p.bytes);
    }
    unsigned demand(uint64_t epoch)const{
        unsigned peak=0;for(const auto& p:periods)if(p.id && epoch>=p.id && epoch-p.id<periods.size())
            peak=std::max(peak,p.bytes);
        return peak;
    }
};
inline unsigned allowance(unsigned demand,uint64_t freeVA,uint64_t freePhys){
    constexpr uint64_t virtualReserve=768ull*MiB,physicalReserve=1024ull*MiB;
    if(freeVA<=virtualReserve || freePhys<=physicalReserve)return 0;
    // Charge four bytes of available headroom per additional Stock-accounted byte.
    const uint64_t space=std::min(freeVA-virtualReserve,freePhys-physicalReserve)/4;
    return unsigned(std::min<uint64_t>({demand,maximum,space}));
}
}

