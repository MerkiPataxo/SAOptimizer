#include "core.hpp"
#include <cstring>
#include <iostream>
int main() {
    using namespace sa;
    constexpr uint32_t stamp=0x427101CA, image=0x1177000;
    if (!gtaVersion(14383616,0x42457C,0,image) || gtaVersion(14383615,0x42457C,0,image) ||
        !gtaVersion(14383616,0x424570,stamp,image) ||
        gtaVersion(14383616,0x424570,stamp+1,image) ||
        gtaVersion(14383616,0x424570,stamp,image-1) ||
        gtaVersion(14383615,0x424570,stamp,image) ||
        gtaVersion(14383616,0x424571,stamp,image) ||
        gtaVersion(14383616,0x42457C,0,0x897C2B)) return 1;
    if (sampVersion(0x31DF13,0) || sampVersion(0x12345,0x5542F47A)) return 2;
    if (!sampVersion(0x31DF13,0x5542F47A) || !sampVersion(0xCC4D0,0x5C0B4243) ||
        !sampVersion(0xFDB60,0x5A6A3130)) return 3;
    if (std::strcmp(sampVersion(0xCC4D0,0x5C0B4243),"0.3.7-R3-1") ||
        sampVersion(0xCC4D0,0x5542F47A) || sampVersion(0xCC4D1,0x5C0B4243)) return 7;
    uint8_t a[]{0xA1,0x28,0x7C,0xC9,0};
    uint8_t b[]{0x8B,0x0D,0x28,0x7C,0xC9,0};
    if (!references(a,0xC97C28) || !references(b,0xC97C28) ||
        references({a,4},0xC97C28) || references(b,0xC97C29)) return 4;
    b[1]=0x01;
    if (references(b,0xC97C28)) return 5;
    std::array<double,100> t{};
    for (size_t i=0;i<t.size();++i) t[i]=double(100-i);
    auto r=summarize(t);
    if (r.mean!=50.5 || r.p95!=95 || r.p99!=99 || r.low!=10 ||
        r.minimum!=1 || r.maximum!=100 || summarize({}).low!=0) return 6;
    std::cout<<"Versoes, assinaturas e percentis OK\n";
}
