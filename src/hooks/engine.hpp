#pragma once
#include "spatial.hpp"
namespace sa::engine {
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
