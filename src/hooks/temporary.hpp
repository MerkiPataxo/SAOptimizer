#pragma once
#include "plugin.hpp"
#include <array>
#include <cstring>

namespace sa::temporary {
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
inline size_t cursor=0;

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
    return idle[((n^(hint*33u)^(hint>>16)^unsigned(zero))*2654435761u)>>25];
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
            for (auto& b:byRequest(bytes,hint,zero).slot) {
                if (b.ptr && !b.preparing && b.bytes==bytes && b.hint==hint && b.callocBlock==zero) {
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
inline void __cdecl release(void* p) {
    if (p && active.load()) {
        Lock lock;
        auto b=forget(p);
        if (active.load() && b.ptr) {
            for (auto& s:byRequest(b.bytes,b.hint,b.callocBlock).slot) {
                if (!s.ptr) {
                    b.clean=false;
                    s=b;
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
        for (size_t i=0;i<idle.size()*4;++i) {
            const auto k=cursor++%(idle.size()*4);
            auto& b=idle[k/4].slot[k%4];
            if (b.ptr && b.callocBlock && !b.clean && !b.preparing) {
                b.preparing=true; work=&b; break;
            }
        }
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
        stats.retained=0;
    }
    for (size_t i=0;i<count;++i) original.release(pending[i]);
}
bool start();
void stopPool();
bool owned();
}
