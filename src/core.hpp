#pragma once
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <cstddef>
#include <span>

namespace sa {
inline const char* sampVersion(uint32_t entry, uint32_t stamp) noexcept {
    if (entry == 0x31DF13 && stamp == 0x5542F47A) return "0.3.7-R1";
    if (entry == 0xCC4D0 && stamp == 0x5C0B4243) return "0.3.7-R3-1";
    if (entry == 0xFDB60 && stamp == 0x5A6A3130) return "0.3.DL-R1";
    return nullptr;
}

inline bool gtaVersion(uint64_t size, uint32_t entry, uint32_t stamp, uint32_t image) noexcept {
    if (size != 14383616 || image < 0x897C2C) return false;
    if (entry == 0x42457C) return true;
    return entry == 0x424570 && stamp == 0x427101CA && image == 0x1177000;
}

// Procura referências absolutas x86 por MOV. Nunca usa o resultado como endereço de salto.
inline bool references(std::span<const uint8_t> data, uint32_t target) noexcept {
    const std::array<uint8_t,4> bytes{uint8_t(target),uint8_t(target>>8),
        uint8_t(target>>16),uint8_t(target>>24)};
    for (size_t i=1; i+4<=data.size(); ++i) {
        if (data[i]!=bytes[0]) continue;
        const bool eax = data[i-1]==0xA1 || data[i-1]==0xA3;
        const bool mov = i>=2 && (data[i-2]==0x8B || data[i-2]==0x89)
                             && (data[i-1]&0xC7)==0x05;
        if ((eax || mov) && std::equal(bytes.begin(), bytes.end(), data.begin()+i)) return true;
    }
    return false;
}

struct Report {
    double mean{}, p95{}, p99{}, minimum{}, maximum{}, low{};
};
inline Report summarize(std::span<double> a) {
    if (a.empty()) return {};
    std::sort(a.begin(),a.end());
    const size_t n = a.size(), tail = (n+99)/100;
    double total=0, slow=0;
    for (size_t i=0;i<n;++i) {
        total+=a[i];
        if (i>=n-tail) slow+=a[i];
    }
    return {total/n,a[(95*n-1)/100],a[(99*n-1)/100],a.front(),a.back(),
            slow>0 ? 1000.0*tail/slow : 0};
}
struct Sample { double interval, present, wait; };
}
