#pragma once
#include <windows.h>
#include <d3d9.h>
#include <atomic>
#include <string>
#include "core.hpp"
namespace sa {
struct Options {
    bool safe=true, log=true, stats=false, cache=false, timer=false, streaming=false;
    bool priority=false, overlay=false;
    bool parallel=false, allocator=false, asyncIO=false;
    bool profiler=false, visibility=false, adaptive=false, predict=false;
    bool batches=false, instances=false, collision=false;
    unsigned workers=0,simd=1;
    bool renderList{},transform{},distance{},parallelVis{},grid{},scheduler{},tests{},fxParallel{};
    bool objects{},gpu{},occlusion{},spatialIO{},background{},smart{},benchmark{},guard{};
    bool scanCache() const {return renderList || transform || occlusion;}
    bool engine() const {return profiler || visibility || predict || batches || collision ||
        scanCache() || tests || fxParallel || objects || benchmark;}
    DWORD affinity=0;
    unsigned fps=0;
};
inline Options opt;
inline bool rasterMode{};
inline std::wstring folder;
inline std::atomic_bool stop{false}, enabled{false};
inline std::atomic_uint skipped{}, checked{}, lost{}, drops{}, timerErrors{}, resets{};
inline constexpr DWORD deviceSlot=0xC97C28, usedSlot=0x8E4CB4, queueSlot=0x8E4CB8;
inline bool readAt(const void* p,void* dst,size_t n) noexcept {
    SIZE_T done=0;
    return ReadProcessMemory(GetCurrentProcess(),p,dst,n,&done)!=0 && done==n;
}
template<typename T> bool read(const void* p,T& out) noexcept {return readAt(p,&out,sizeof out);}
bool configure(HMODULE self);
bool parseOptions(const std::wstring& name);
void log(const char* fmt,...) noexcept;
bool detect();
bool hasReference(DWORD target);
bool install();
bool deviceCurrent() noexcept;
void removeHooks();
void flush(bool last);
void memoryReport();
void streamingInit();
void streamingReport();
bool startEngineJobs();
struct Activity {
    bool pool{}, io{}, parallel{};
    unsigned hits{}, reads{}, retained{};
};
Activity engineActivity() noexcept;
void reportEngineJobs();
inline std::atomic_bool hudIdle{false};
bool canSkipOverlayPoll() noexcept;
bool prepareCommand(const char* version,HMODULE module);
void registerCommand(IDirect3DDevice9* device) noexcept;
void commandReport() noexcept;
void hudSample() noexcept;
void hudClose() noexcept;
void hudInvalidate() noexcept;
void hudDraw(IDirect3DDevice9* device) noexcept;
void hudFrame(int64_t ticks) noexcept;
void stopEngineJobs();
void schedule(bool on);
int64_t now() noexcept;
bool initClock();
bool foreground() noexcept;
void invalidateClock() noexcept;
void pace() noexcept;
void submitted(int64_t start, int64_t before, int64_t end) noexcept;
}
