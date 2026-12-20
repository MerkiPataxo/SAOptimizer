#pragma once
#include "spatial.hpp"
namespace sa::engine {
// Encaminhamento presente na variante US com entrada 00424570.
namespace fx {
constexpr DWORD entry=0x49E650, bridge=0x404D1E, render=0x4A92A0;
using Code=std::array<BYTE,10>;
inline bool originalRoute(const Code& head,const Code& redirect) {
    auto jumps=[](const BYTE* p,DWORD from,DWORD to) {
        DWORD rel{};
        std::memcpy(&rel,p+1,4);
        return p[0]==0xE9 && from+5+rel==to;
    };
    DWORD system{};
    std::memcpy(&system,redirect.data()+1,4);
    return jumps(head.data(),entry,bridge) && redirect[0]==0xB9 && system==0xA9AE80 &&
           jumps(redirect.data()+5,bridge+5,entry+5) && jumps(head.data()+5,entry+5,render);
}
}
enum Phase {List,Visibility,Streaming,World,Particles,Scene,Count};
enum Detail {FxUpdate,Sectors,Shift,Planes,Details};
struct Profile {
    double detail[Details]{};
    unsigned calls[Details]{};
    unsigned checkedModels{},splitModels{},triangles{};
    bool planeWorker{};
    double ms[Count]{};
    unsigned valid{},objects{},draws{},cached{},groups{},instances{},checks{};
};
inline std::atomic_uint drawCount{},groupCount{},instanceCount{};
inline std::atomic_bool quitting{},restored{true};
inline std::atomic_bool drawing{};
inline std::atomic_bool profileReady{};
inline Profile latest{};
inline SRWLOCK reportLock=SRWLOCK_INIT;
inline bool snapshot(Profile& p) {
    if (!profileReady.load() || !TryAcquireSRWLockShared(&reportLock)) return false;
    p=latest;ReleaseSRWLockShared(&reportLock);return true;
}
bool installRaster(void* replacement);
void removeRaster();
void prepare();
void frame(IDirect3DDevice9* d);
void report();
void finish();
void reset();
void note(unsigned id,spatial::Point p,float distance);
void spritePass(void(__cdecl* original)(),IDirect3DDevice9* d);
void spriteReset();
void spriteInit();
#ifdef SA_BATCH_TEST
bool verifySpriteSequence();
#endif
inline std::atomic_bool parallelVisibility{},planeActive{};
}
