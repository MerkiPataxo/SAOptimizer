#pragma once
#include "plugin.hpp"
#include <array>
#include <bit>
#include <cstring>

namespace sa::temporary {
constexpr uintptr_t memoryOffset=0x134;
inline bool tableFits(uintptr_t base) {
    return base>=0x10000 && !(base&3) &&
        base<=UINTPTR_MAX-memoryOffset-4*sizeof(DWORD)+1;
}
constexpr uintptr_t freeTarget=0x82413F;
inline bool originalFree(uintptr_t address,const std::array<BYTE,12>& bytes) {
    if (address!=0x72F430 || bytes[0]!=0xE9) return false;
    uint32_t offset{};
    std::memcpy(&offset,bytes.data()+1,4);
    return address+5+offset==freeTarget;
}
using Alloc=void* (__cdecl*)(size_t,uint32_t);
using Free=void (__cdecl*)(void*);
using Resize=void* (__cdecl*)(void*,size_t,uint32_t);
using Zero=void* (__cdecl*)(size_t,size_t,uint32_t);
struct Callbacks { Alloc alloc; Free release; Resize resize; Zero zero; };
static_assert(sizeof(Callbacks)==16);

struct Block {
    void* ptr{};
    size_t bytes{};
    uint32_t hint{};
    bool callocBlock{}, clean{}, preparing{};
};
struct Bucket { Block slot[4]{}; };
struct Counters {
    std::atomic_uint hits{},misses{},retained{},prepared{},clearedHits{};
};
inline Counters stats;
inline Callbacks original{};
inline std::atomic_bool active{};
inline SRWLOCK guard=SRWLOCK_INIT;
inline std::array<Bucket,512> live{};
inline std::array<Bucket,128> idle{};
inline std::atomic_uint budget{2u<<20};
inline HANDLE wake{};
struct FreeQueue {
    std::array<uint32_t,16> bits{};
    uint32_t groups{};
    void remove(unsigned k) {
        unsigned g=k>>5;
        bits[g]&=~(1u<<(k&31));
        if (!bits[g]) groups&=~(1u<<g);
    }
    void push(unsigned k) {
        unsigned g=k>>5;
        const bool empty=!groups;
        bits[g]|=1u<<(k&31);groups|=1u<<g;
        if (empty && wake) SetEvent(wake);
    }
    unsigned pop() {
        if (!groups) return 512;
        unsigned g=std::countr_zero(groups);
        unsigned k=g*32+std::countr_zero(bits[g]);
        remove(k);return k;
    }
};
inline FreeQueue waiting;
inline unsigned slotIndex(const Bucket& bucket,const Block& b) {
    return unsigned((&bucket-idle.data())*4+(&b-bucket.slot));
}

struct Lock {
    Lock(){AcquireSRWLockExclusive(&guard);}
    ~Lock(){ReleaseSRWLockExclusive(&guard);}
    Lock(const Lock&)=delete;
    Lock& operator=(const Lock&)=delete;
};
inline bool eligible(size_t bytes,uint32_t hint) {
    const auto duration=hint&0x00ff0000u;
    return bytes>=16 && bytes<=4096 && !(hint&0xff000000u) &&
           (duration==0x10000u || duration==0x20000u);
}
inline Bucket& byPointer(void* p) {
    return live[((uintptr_t(p)>>4)*2654435761u)>>23];
}
inline Bucket& byRequest(size_t n,uint32_t hint,bool zero) {
    const unsigned sizeClass=std::bit_width(unsigned(n)-1)-4;
    const unsigned tag=unsigned(n)^(hint*33u)^(hint>>16)^unsigned(zero);
    return idle[(std::min(7u,sizeClass)*16)+((tag*2654435761u)>>28)];
}
inline bool track(Block b) {
    auto& group=byPointer(b.ptr);
    for (auto& s:group.slot) if (s.ptr==b.ptr) {s=b;return true;}
    for (auto& s:group.slot) if (!s.ptr) {s=b;return true;}
    return false;
}
inline Block forget(void* ptr) {
    for (auto& b:byPointer(ptr).slot) if (b.ptr==ptr) {
        auto previous=b; b={}; return previous;
    }
    return {};
}
inline void* obtain(size_t bytes,uint32_t hint,bool zero,size_t count,size_t unit) {
    auto fallback=[&](){return zero ? original.zero(count,unit,hint) : original.alloc(bytes,hint);};
    if (!active.load() || !eligible(bytes,hint)) return fallback();
    Block found{};
    {
        Lock lock;
        if (active.load()) {
            auto& bucket=byRequest(bytes,hint,zero);
            for (auto& b:bucket.slot) {
                if (b.ptr && !b.preparing && b.bytes==bytes && b.hint==hint && b.callocBlock==zero) {
                    waiting.remove(slotIndex(bucket,b));
                    found=b;
                    b={};
                    stats.retained-=unsigned(bytes);
                    track(found);
                    break;
                }
            }
        }
    }
    if (found.ptr) {
        ++stats.hits;
        if (zero && found.clean) ++stats.clearedHits;
        if (zero && !found.clean) std::memset(found.ptr,0,bytes);
        return found.ptr;
    }
    ++stats.misses;
    void* p=fallback();
    if (p) {
        Lock lock;
        if (active.load()) track({p,bytes,hint,zero,false});
    }
    return p;
}
inline void* __cdecl allocate(size_t bytes,uint32_t hint) {
    return obtain(bytes,hint,false,1,bytes);
}
inline void* __cdecl zeroed(size_t count,size_t unit,uint32_t hint) {
    if (!unit || count>SIZE_MAX/unit) return original.zero(count,unit,hint);
    return obtain(count*unit,hint,true,count,unit);
}
inline void trimOne() {
    void* victim=nullptr;
    {
        Lock lock;
        if (!active || stats.retained<=budget.load()) return;
        static unsigned next{};
        auto& bucket=idle[next++%idle.size()];
        for (auto& b:bucket.slot) if (b.ptr && !b.preparing) {
            waiting.remove(slotIndex(bucket,b));
            victim=b.ptr;
            stats.retained-=unsigned(b.bytes);
            b={};
            break;
        }
    }
    if (victim) original.release(victim);
}
inline void __cdecl release(void* p) {
    if (opt.adaptive && stats.retained>budget.load()) trimOne();
    if (p && active.load()) {
        Lock lock;
        auto b=forget(p);
        if (active.load() && b.ptr) {
            auto& bucket=byRequest(b.bytes,b.hint,b.callocBlock);
            for (auto& s:bucket.slot) {
                if (stats.retained.load()+b.bytes>budget.load()) break;
                if (!s.ptr) {
                    b.clean=false;
                    s=b;
                    if (b.callocBlock) waiting.push(slotIndex(bucket,s));
                    stats.retained+=unsigned(b.bytes);
                    return;
                }
            }
        }
    }
    original.release(p);
}
inline void* __cdecl resize(void* p,size_t n,uint32_t hint) {
    if (p && active.load()) { Lock lock; forget(p); }
    return original.resize(p,n,hint);
}
// Reserva o bloco antes de zerar. A thread do jogo nunca espera pelo memset.
inline bool prepare() {
    Block* work=nullptr;
    {
        Lock lock;
        if (!active.load()) return false;
        const auto k=waiting.pop();
        if (k==512) return false;
        work=&idle[k/4].slot[k%4];
        work->preparing=true;
    }
    if (!work) return false;
    std::memset(work->ptr,0,work->bytes);
    ++stats.prepared;
    {
        Lock lock;
        work->clean=true;
        work->preparing=false;
    }
    return true;
}
inline void drain() {
    active=false;
    std::array<void*,512> pending{};
    size_t count=0;
    {
        Lock lock;
        for (auto& group:idle) for (auto& b:group.slot) {
            if (b.ptr) pending[count++]=b.ptr;
            b={};
        }
        for (auto& group:live) group={};
        waiting={};
        stats.retained=0;
    }
    for (size_t i=0;i<count;++i) original.release(pending[i]);
}
bool start();
void stopPool();
bool owned();
}
