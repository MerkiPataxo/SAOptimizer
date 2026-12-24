#pragma once
#include "plugin.hpp"
#include <cstring>

namespace sa::scene {
// VisibleLodPtrs=unlimited pode realocar o vetor. Só se aceita mudança no
// operando de dados de MOV ECX,[ESI*4+base], com chamada e contador originais.
using Loop=std::array<BYTE,26>;
inline DWORD listAddress(const Loop& loop) {
    if(loop[0]!=0x8b || loop[1]!=0x0c || loop[2]!=0xb5 || loop[7]!=0x51 ||
       loop[8]!=0xe8 || loop[13]!=0xa1 || loop[18]!=0x83 || loop[19]!=0xc4 ||
       loop[20]!=4 || loop[21]!=0x46 || loop[22]!=0x3b || loop[23]!=0xf0 ||
       loop[24]!=0x7c || loop[25]!=0xe6) return 0;
    DWORD base{},count{};
    std::memcpy(&base,&loop[3],4);std::memcpy(&count,&loop[14],4);
    return count==0xB76840 && base>=0x10000 && !(base&3) && base<=0xFFFFBFFF?base:0;
}
inline bool compatible(const Loop& disk,const Loop& live) {
    if(listAddress(disk)!=0xB748F8 || !listAddress(live)) return false;
    return std::equal(disk.begin()+7,disk.end(),live.begin()+7);
}
struct List {
    std::array<DWORD,4096> entities{};
    unsigned count{};
    bool snapshot(const Loop& loop,unsigned n) {
        count=0;
        const auto base=listAddress(loop);
        if(!base || n<2 || n>entities.size() ||
           !readAt(reinterpret_cast<void*>(base),entities.data(),n*sizeof(DWORD))) return false;
        count=n;
        return true;
    }
};
struct Pose {
    void* object{};
    uintptr_t matrix{};
    unsigned short model{};
    std::array<BYTE,64> bytes{};
    bool operator==(const Pose&) const=default;
    void load(void* entity) {
        auto p=uintptr_t(entity);
        object=entity;
        std::memcpy(&model,reinterpret_cast<void*>(p+0x22),2);
        std::memcpy(&matrix,reinterpret_cast<void*>(p+0x14),4);
        std::memcpy(bytes.data(),reinterpret_cast<void*>(matrix?matrix:p+4),matrix?64:16);
    }
};
struct Bounds {
    std::array<BYTE,40> bytes{};
    bool operator==(const Bounds&) const=default;
};
struct Decision {
    Pose key;Bounds bounds;unsigned epoch,active;bool answer;
    bool matches(unsigned generation,unsigned occluders,const Pose& p,const Bounds& b) const {
        return epoch==generation && active==occluders && key==p && bounds==b;
    }
};
}
