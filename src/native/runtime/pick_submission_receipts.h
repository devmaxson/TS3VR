#pragma once
#include <array>
#include <cstddef>
#include <cstdint>

namespace ts3vr {
// Metadata for an observed native single-pending query. The pointer is only a
// routing key: each actual submission starts a new serial, even if every
// camera/pixel byte equals the preceding submission. No graphics ownership.
// Caller serializes access and never holds its lock across native work.
template<class Payload, std::size_t Capacity> class PickSubmissionReceipts {
public:
    struct Receipt { std::uintptr_t owner=0; std::uint64_t serial=0; Payload payload{}; };
    std::uint64_t begin(std::uintptr_t owner,const Payload& payload) {
        if(!owner)return 0;
        Receipt* available=nullptr;
        for(auto& item:items_) {
            if(item.owner==owner){available=&item;break;}
            if(!item.owner&&!available)available=&item;
        }
        if(!available)return 0; // Do not evict another pending native query.
        if(++serial_==0)++serial_;
        *available={owner,serial_,payload};return serial_;
    }
    Receipt peek(std::uintptr_t owner) const {
        for(const auto& item:items_)if(item.owner==owner&&owner)return item;
        return {};
    }
    Receipt take(std::uintptr_t owner,std::uint64_t serial) {
        if(!serial)return {};
        for(auto& item:items_)if(item.owner==owner&&item.serial==serial){
            const auto result=item;item={};return result;
        }
        return {};
    }
    void invalidate(std::uintptr_t owner) {
        for(auto& item:items_)if(item.owner==owner)item={};
    }
private:
    std::array<Receipt,Capacity> items_{};
    std::uint64_t serial_=0;
};
}
