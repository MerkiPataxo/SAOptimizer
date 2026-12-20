#pragma once
#include <array>
#include <cstdint>
#include <cstring>

namespace sa::raster {
inline constexpr uint32_t site=0x7EE383, target=0x7FB1A0;
static_assert((site+1)%4==0);
using Code=std::array<uint8_t,12>;

inline bool compatible(const Code& file,const Code& live,const Code& routine,const Code& current) {
    if (file!=live || routine!=current || live[0]!=0xE8 || live[5]!=0x83 ||
        live[6]!=0xC4 || live[7]!=12 || current[0]!=0xA1) return false;
    uint32_t relative{},instance{};
    std::memcpy(&relative,live.data()+1,4);
    std::memcpy(&instance,current.data()+1,4);
    return site+5+relative==target && instance==0xC97B24;
}

template<class Begin,class Show,class Finish>
auto submit(Begin begin,Show show,Finish finish) {
    const bool active=begin();
    auto result=show();
    if (active) finish(result!=nullptr);
    return result;
}
}
