#include "plugin.hpp"
#include "measure.hpp"
#include <mmsystem.h>
#include <intrin.h>
namespace sa {
static int64_t frequency{}, deadline{}, previous{};
static std::array<Sample,4096> ring{};
static std::atomic_uint head{},tail{};
static std::array<double,4096> history{};
static size_t count=0;
static double cost=0,waiting=0;
int64_t now() noexcept {
    LARGE_INTEGER v{};
    return QueryPerformanceCounter(&v) ? v.QuadPart : 0;
}
bool initClock() {
    LARGE_INTEGER f{};
    if (!QueryPerformanceFrequency(&f) || f.QuadPart<=0) return false;
    frequency=f.QuadPart; return true;
}
bool foreground() noexcept {
    DWORD pid=0;
    return GetWindowThreadProcessId(GetForegroundWindow(),&pid)!=0 && pid==GetCurrentProcessId();
}
void invalidateClock() noexcept { previous=deadline=0;measure::bench.last=0; }

void pace() noexcept {
    if (!opt.fps) return;
    const int64_t step=frequency/opt.fps;
    auto t=now();
    if (!t || !deadline || t>deadline+step || deadline>t+step) {
        deadline=t+step; return;
    }
    const auto left=deadline-t;
    if (left>frequency/500) {
        bool changed=false;
        if (opt.timer) {
            changed=timeBeginPeriod(1)==TIMERR_NOERROR;
            if (!changed) ++timerErrors;
        }
        Sleep(DWORD(left*1000/frequency-1));
        if (changed && timeEndPeriod(1)!=TIMERR_NOERROR) ++timerErrors;
    }
    while ((t=now())!=0 && t<deadline && enabled.load(std::memory_order_relaxed)) _mm_pause();
    deadline = t>deadline+step ? t+step : deadline+step;
}
void submitted(int64_t start,int64_t before,int64_t end) noexcept {
    measure::bench.frame(end,frequency);
    if (!opt.stats) return;
    const auto prior=previous;
    previous=end;
    if (!prior || !start || before<start || end<before || end<=prior) return;
    const auto h=head.load(std::memory_order_relaxed);
    if (h-tail.load(std::memory_order_acquire)>=ring.size()) { ++drops; return; }
    const double ms=1000.0/double(frequency);
    ring[h%ring.size()]={double(end-prior)*ms,double(end-before)*ms,double(before-start)*ms};
    head.store(h+1,std::memory_order_release);
}
static void report() {
    if (!count) return;
    auto r=summarize({history.data(),count});
    log("t=%llu n=%zu FPS=%.2f low1=%.2f FPS_min=%.2f ms_media=%.3f p95=%.3f p99=%.3f min=%.3f max=%.3f Present_ms=%.3f espera_ms=%.3f",
        GetTickCount64(),count,1000/r.mean,r.low,1000/r.maximum,r.mean,r.p95,r.p99,r.minimum,r.maximum,cost/count,waiting/count);
    count=0; cost=waiting=0;
}
void flush(bool last) {
    measure::Result r{};
    if (measure::bench.finish(r))
        log("Benchmark n=%u segundos=%.2f FPS=%.2f low1=%.2f low0.1=%.2f p99_ms=%.3f pior_ms=%.3f acima_33ms=%u",
            r.n,r.seconds,r.fps,r.low,r.tail,r.p99,r.worst,r.hitches);
    unsigned i=tail.load(std::memory_order_relaxed);
    const auto end=head.load(std::memory_order_acquire);
    while (i!=end) {
        auto s=ring[i%ring.size()]; ++i;
        history[count++]=s.interval; cost+=s.present; waiting+=s.wait;
        if (count>=600) report();
    }
    tail.store(i,std::memory_order_release);
    if (last) report();
    if (opt.stats || opt.cache) log("Consultas=%u filtradas=%u descartes=%u falhasPresent=%u resets=%u falhasTimer=%u",
        checked.exchange(0),skipped.exchange(0),drops.exchange(0),lost.exchange(0),resets.exchange(0),timerErrors.exchange(0));
}
}
