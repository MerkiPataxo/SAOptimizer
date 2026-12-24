#pragma once
#include "plugin.hpp"

namespace sa::measure {
enum Module { Visibility, Collision, Particles, Objects, Prediction, Total };
inline std::atomic_uint pauses{},workers{},splits{},listed{},transformed{},hidden{},distances{},
    cells{},predicted{},prepared{},avoided{},culled{},groups{},instances{},rejected{},routes{};
struct Budget {
    std::atomic_uint runs{},saved{};
    std::atomic_ullong microseconds{};
    unsigned streak{};
    ULONGLONG until{};
    bool allowed(ULONGLONG t) const {return !opt.guard || t>=until;}
    void charge(unsigned us,unsigned benefit,ULONGLONG t) {
        ++runs;saved+=benefit;microseconds+=us;
        if (!opt.guard) return;
        if (us>900 || (!benefit && us>12)) ++streak;
        else streak=0;
        if (streak>=8) {streak=0;until=t+5000;++pauses;}
    }
};
inline Budget costs[Total];
inline unsigned elapsed(int64_t begin,int64_t end,int64_t hz) {
    return hz>0 && end>=begin ? unsigned((end-begin)*1000000/hz) : 0;
}

// Um produtor em Present, um consumidor no serviço. A ordenação nunca ocorre no quadro.
enum Stage {Idle, Running, Pending, Computing, Ready};
struct Result {unsigned n{};double seconds{},fps{},low{},tail{},p99{},worst{};unsigned hitches{};};
struct Benchmark {
    std::array<double,65536> ms{};
    std::atomic<Stage> stage{Idle};
    std::atomic_int request{};
    std::atomic_uint seconds{},samples{};
    unsigned n{};
    int64_t last{},duration{};
    bool automatic{};
    Result result{};
    SRWLOCK lock=SRWLOCK_INIT;
    void frame(int64_t tick,int64_t hz) {
        if (!hz || tick<=0 || stage==Computing || stage==Pending) return;
        int cmd=request.exchange(0);
        if (cmd || (opt.benchmark && !automatic)) {
            automatic=true;
            if (cmd<0) {
                if (stage==Running) stage=n?Pending:Idle;
                return;
            }
            n=0;last=tick;duration=0;seconds=0;samples=0;stage=Running;
            return;
        }
        if (stage!=Running) return;
        auto diff=tick-last;
        bool ok=last && diff>0;
        last=tick;
        if (!ok) return;
        duration+=diff;
        ms[n++]=1000.*diff/hz;
        samples=n;seconds=unsigned(duration/hz);
        if (duration>=120*hz || n==ms.size()) stage=Pending;
    }
    bool finish(Result& r) {
        Stage state=Pending;
        if (!stage.compare_exchange_strong(state,Computing)) return false;
        auto s=summarize({ms.data(),n});
        double sum=0;
        const unsigned worst=(n+999)/1000;
        for(unsigned i=n-worst;i<n;++i) sum+=ms[i];
        r={n,s.mean*n*.001,1000./s.mean,s.low,1000.*worst/sum,s.p99,s.maximum,
           unsigned(std::count_if(ms.begin(),ms.begin()+n,[](double x){return x>33.333333;}))};
        AcquireSRWLockExclusive(&lock);result=r;ReleaseSRWLockExclusive(&lock);
        stage=Ready;
        return true;
    }
    Result snapshot() {
        AcquireSRWLockShared(&lock);auto r=result;ReleaseSRWLockShared(&lock);return r;
    }
};
inline Benchmark bench;
}
