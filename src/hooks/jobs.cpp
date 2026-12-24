#include "ahead.hpp"
#include "engine.hpp"
#include "prediction.hpp"
#include "temporary.hpp"
#include <process.h>
namespace sa {
namespace {
constexpr DWORD flagsSlot=0x8E3FE0, fileHandles=0x8E4010, descriptors=0x8E48D8;
constexpr DWORD infoTable=0x8E4CC0, baseSlot=0x9654B4, firstSlot=0x8E4C58, lastSlot=0x8E4C54;
constexpr int firstId=26314, lastId=26315;
constexpr DWORD at(int i){return infoTable+DWORD(i)*sizeof(ahead::Entry);}
template<typename T> bool get(DWORD a,T& value) noexcept {
    return read(reinterpret_cast<const void*>(a),value);
}
static bool compatible() {
    DWORD base{},start{},end{},flags{};
    return get(baseSlot,base) && base==infoTable && get(firstSlot,start) && start==at(firstId) &&
        get(lastSlot,end) && end==at(lastId) && get(flagsSlot,flags) && !(flags&FILE_FLAG_NO_BUFFERING);
}
using spatial::Point;
struct Hint {Point point{};float distance{};ULONGLONG time{};};
struct History {ULONGLONG first{},last{};unsigned repeats{};};
static std::array<Hint,20000> hints{};
static std::array<History,26314> past{};
static SRWLOCK hintLock=SRWLOCK_INIT;
static HANDLE signal{};
static spatial::Motion motion{};
static prediction::Grid grid;
static prediction::Distances distances;
static ULONGLONG nextPrediction{};
static Point destination[2]{};
static std::atomic_uint cacheHits{},cancelled{};
static bool speculative[2]{};
static int64_t hz{};
static uint64_t available=UINT64_MAX;
static ULONGLONG lastCheck{};
static std::atomic_uint unloaded{},observed{},noData{};
static void position(ULONGLONG t) {
    if (t-lastCheck<250) return;
    const auto seconds=(t-lastCheck)*.001f;
    lastCheck=t;
    MEMORYSTATUSEX m{};m.dwLength=sizeof m;
    if (GlobalMemoryStatusEx(&m)) available=std::min(m.ullAvailPhys,m.ullAvailVirtual);
    Point p{};float heading{};
    if (!get(0xB76870,p) || !p.valid() || !get(0xB7684C,heading) || !std::isfinite(heading)) return;
    auto& eye=motion.eye;
    Point drift{(p.x-eye.x)/seconds,(p.y-eye.y)/seconds,(p.z-eye.z)/seconds};
    if (!drift.valid() || std::abs(drift.x)>150 || std::abs(drift.y)>150) drift={};
    eye=p;motion.forward={-std::sin(heading),std::cos(heading),0};
    BYTE focus{};DWORD ped{},vehicle{};Point speed{};
    if (get(0xB7CD74,focus) && focus<2 && get(0xB7CD98+0x190*focus,ped) &&
        ped>=65536 && ped<0xFFFFF000 && get(ped+0x58C,vehicle) &&
        vehicle>=65536 && vehicle<0xFFFFF000 && get(vehicle+0x44,speed) &&
        std::abs(speed.x)<4 && std::abs(speed.y)<4 && std::abs(speed.z)<4 &&
        drift.x*speed.x+drift.y*speed.y>0) {
        drift.x=.5f*drift.x+25.f*speed.x;
        drift.y=.5f*drift.y+25.f*speed.y;
    }
    motion.velocity=drift;
}
struct Recent {ahead::Region r{};ULONGLONG time{};int id{};bool evaluated{};};
static std::array<Recent,64> seen{};
static size_t cursor=0;
static std::array<ahead::Lane,2> lanes{};
static std::atomic_uint submittedIO{},finishedIO{},failedIO{},kb{},invalid{},suppressed{};
static std::atomic_bool pendingStop{}, incompatible{};
static bool preload=false, pool=false;
static HANDLE worker=nullptr;
static ULONGLONG windowStart{};
static DWORD used=0;
static void update(ahead::Lane& lane,bool cancel) {
    const auto done=lane.completed,errors=lane.failed;
    lane.poll(cancel);
    if (lane.completed!=done) {++finishedIO;kb+=lane.region.bytes/1024;}
    if (lane.failed!=errors) ++failedIO;
}
static void processQueue() {
    for (auto& lane:lanes) update(lane,false);
    int count=0;
    if (!get(queueSlot,count) || count<0 || count>26312 || !foreground()) return;
    if (!compatible()) {incompatible=true;return;}
    const auto t=GetTickCount64();
    if (t-windowStart>=1000) {used=0;windowStart=t;}
    if (opt.predict || opt.smart) {
        position(t);
        for(auto& old:seen) if (old.time && !old.evaluated && t-old.time>=2500) {
            old.evaluated=true;
            ahead::Entry e{};
            if (!get(at(old.id),e)) ++noData;
            else if (e.state==1) ++observed;
            else if (e.state==0) ++unloaded;
            else ++noData;
        }
    }
    auto target=prediction::target(motion);
    const bool idle=!count && opt.background && t>=nextPrediction &&
        available>=(256u<<20) && measure::costs[measure::Prediction].allowed(t) &&
        motion.velocity.x*motion.velocity.x+motion.velocity.y*motion.velocity.y>4;
    for(unsigned i=0;i<lanes.size();++i) if(speculative[i] && lanes[i].busy &&
            (count || available<(256u<<20) || distances.distance(destination[i],target)>64)) {
        for(auto& x:seen) if(x.r==lanes[i].region) x={};
        update(lanes[i],true);++cancelled;
    }
    if (!count && !idle) return;
    if (idle) nextPrediction=t+200;
    unsigned cap=4u<<20;
    if (opt.predict || opt.smart) {
        if (available<(64u<<20)) return;
        if (available<(256u<<20) || (unloaded>=12 && unloaded>observed)) cap=512u<<10;
    }
    if (used>=cap) return;
    ahead::Entry head{};
    if (!get(at(firstId),head) || head.prev!=-1) return;
    int index=head.next,previous=firstId;
    unsigned limit=opt.parallel?2u:1u;
    struct Candidate {int id;ahead::Entry e;float rank;};
    std::array<Candidate,24> rows{};
    int n=0;
    const auto ttl=prediction::lifetime(opt.smart,available,observed.load(),unloaded.load());
    if (idle) {
        const auto start=now();
        prediction::Item items[200]{};
        if (!TryAcquireSRWLockShared(&hintLock)) return;
        unsigned num=grid.query(target,t,items);
        ReleaseSRWLockShared(&hintLock);
        float best=130;
        for(unsigned j=0;j<num;++j) {
            auto& i=items[j];
            float delta=distances.distance(target,i.p);
            if (delta>=best || delta>=distances.distance(motion.eye,i.p)) continue;
            if(std::any_of(seen.begin(),seen.end(),[&](const Recent& x){
                return x.time && x.id==int(i.id) && t-x.time<ttl;
            })) continue;
            ahead::Entry e{};
            if (!get(at(i.id),e) || e.state || e.img>=8 || !e.sectors) continue;
            best=delta;
            rows[0]={int(i.id),e,-delta};n=1;
        }
        measure::costs[measure::Prediction].charge(measure::elapsed(start,now(),hz),n,t);
        if (!n) return;
        ++measure::predicted;
    }
    for(int j=0;j<std::min(count,opt.predict?24:8) && index!=lastId;++j) {
        if (index<0 || index>=26312) return;
        ahead::Entry e{};
        if (!get(at(index),e) || e.prev!=previous || e.state!=2) {++invalid;return;}
        previous=index;index=e.next;
        if (e.img>=8) continue;
        float rank=-float(j);
        if (opt.predict) {
            auto& h=past[previous];
            if (t-h.last>500) {h.first=t;if(t-h.last>30000) h.repeats=0;else ++h.repeats;}
            h.last=t;
            Hint point{};
            if (previous<20000 && TryAcquireSRWLockShared(&hintLock)) {
                point=hints[previous];ReleaseSRWLockShared(&hintLock);
            }
            const bool urgent=(e.flags&0x10)!=0;
            if (point.time && t>=point.time && t-point.time<1500) {
                rank+=spatial::priority(motion,point.point,unsigned(t-h.first),h.repeats,urgent,
                    distances.distance(motion.eye,point.point));
                if(opt.spatialIO) rank+=std::max(0.f,150.f-distances.distance(target,point.point))*.4f;
            }
            else rank+=(urgent?100000.f:0.f)+std::min(3000u,unsigned(t-h.first))*.15f;
        }
        int k=n++;
        while(k && rows[k-1].rank<rank) {rows[k]=rows[k-1];--k;}
        rows[k]={previous,e,rank};
    }
    for(int j=0;j<n;++j) {
        auto free=std::find_if(lanes.begin(),lanes.begin()+limit,[](const auto& x){return !x.busy;});
        if (free==lanes.begin()+limit) return;
        const auto& e=rows[j].e;
        previous=rows[j].id;
        ahead::Archive a{};
        ahead::Region r{};
        if (!get(descriptors+sizeof(a)*e.img,a) || !ahead::plan(e,a,r,idle)) continue;
        if (idle) r.bytes=std::min<DWORD>(r.bytes,64u<<10);
        if (used+r.bytes>cap) continue;
        if (std::any_of(seen.begin(),seen.end(),[&](const Recent& x){return x.time && x.r.id==r.id && x.r.start==r.start &&
                x.r.bytes>=r.bytes && t-x.time<ttl;})) {
            if (opt.smart) ++cacheHits;
            ++suppressed;continue;
        }
        HANDLE source{};
        ahead::Entry check{};
        if (!get(fileHandles+r.id*4,source) || !get(at(previous),check) ||
            check.state!=e.state || check.img!=e.img || check.sectors!=e.sectors || check.offset!=e.offset) {
            ++invalid;return;
        }
        if (free->open(source,r)) {
            speculative[free-lanes.begin()]=idle;
            if(idle) {destination[free-lanes.begin()]=target;++measure::prepared;}
            seen[cursor++%seen.size()]={r,t,previous,false};
            ++submittedIO; used+=r.bytes;
        } else ++failedIO;
    }
}
static unsigned __stdcall run(void*) {
    SetThreadPriority(GetCurrentThread(),THREAD_PRIORITY_BELOW_NORMAL);
    while (!pendingStop.load() && !stop.load()) {
        static ULONGLONG nextIO{};
        if (preload && !incompatible.load() && GetTickCount64()>=nextIO) {
            processQueue();
            if (incompatible.load()) for (auto& lane:lanes) {update(lane,true);lane.finish();}
            nextIO=GetTickCount64()+16;
        }
        if (pool && opt.parallel) {
            int ready=0;
            while(ready<8 && temporary::prepare()) ++ready;
            if (ready==8 && signal) SetEvent(signal);
        }
        if (signal) WaitForSingleObject(signal,preload?16:1000);
        else Sleep(16);
    }
    for (auto& lane:lanes) {update(lane,true);lane.finish();}
    return 0;
}
static bool startAhead() {
    if (!opt.asyncIO) return false;
    if (!hasReference(firstSlot) || !hasReference(queueSlot)) {
        log("AsyncIO inativo. Fila original não confirmada.");return false;
    }
    DWORD flags=0;
    for (unsigned i=0;i<100 && !stop;++i) {
        if (get(flagsSlot,flags) && (flags&FILE_FLAG_NO_BUFFERING)) {
            log("AsyncIO inativo. O GTA abriu os arquivos sem cache (NO_BUFFERING).");return false;
        }
        if (compatible()) return true;
        Sleep(100);
    }
    log("AsyncIO inativo. Tabela ausente, realocada ou modificada.");return false;
}
}
void engine::note(unsigned id,Point p,float distance) {
    if (id>=hints.size() || !p.valid() || !(distance>=0 && distance<100000) ||
        !TryAcquireSRWLockExclusive(&hintLock)) return;
    auto& current=hints[id];
    auto t=GetTickCount64();
    if (t-current.time>150 || distance<=current.distance) {
        current={p,distance,t};
        if (opt.spatialIO && opt.background) grid.add(id,p,t);
    }
    ReleaseSRWLockExclusive(&hintLock);
}
bool startEngineJobs() {
    if (!opt.allocator && !opt.asyncIO) {
        if (opt.parallel && !opt.visibility && !opt.collision) log("Parallel sem trabalho. Ative Allocator, AsyncIO, Visibility ou CollisionPlanes.");
        return false;
    }
    LARGE_INTEGER frequency{};QueryPerformanceFrequency(&frequency);hz=frequency.QuadPart;
    preload=startAhead();
    if (opt.parallel && opt.allocator) signal=CreateEventW(nullptr,FALSE,FALSE,nullptr);
    temporary::wake=signal;
    pool=temporary::start();
    if (!preload && !pool) {
        temporary::wake=nullptr;
        if(signal) {CloseHandle(signal);signal=nullptr;}
        return false;
    }
    if (preload || (pool && opt.parallel)) {
        worker=reinterpret_cast<HANDLE>(_beginthreadex(nullptr,0,run,nullptr,0,nullptr));
        if (!worker) {preload=false;log("Sem thread auxiliar. AsyncIO e preparação paralela desativados.");}
    }
    log("Allocator=%d AsyncIO=%d Parallel=%d",int(pool),int(preload),int(worker && opt.parallel));
    return pool || preload;
}
Activity engineActivity() noexcept {
    const bool rw=pool && temporary::active.load();
    const bool io=preload && !incompatible.load();
    return {rw,io,bool(engine::parallelVisibility || engine::planeActive || (worker && opt.parallel && (rw || io))),
            temporary::stats.hits.load(),finishedIO.load(),temporary::stats.retained.load()};
}
void reportEngineJobs() {
    if (pool && temporary::active && !temporary::owned()) {
        temporary::active=false;
        log("Tabela RenderWare mudou. Suspensão do cache.");
    }
    if (pool) {
        auto& s=temporary::stats;
        if (opt.adaptive) {
            static unsigned oldHits{},oldMisses{};
            MEMORYSTATUSEX m{};m.dwLength=sizeof m;
            const unsigned hits=s.hits.load(),misses=s.misses.load();
            if (GlobalMemoryStatusEx(&m)) {
                temporary::budget=spatial::cacheLimit(m.ullAvailPhys,m.ullAvailVirtual,
                    hits-oldHits,misses-oldMisses,temporary::budget.load());
                log("RW limite_KiB=%u",temporary::budget.load()/1024);
            }
            oldHits=hits;oldMisses=misses;
        }
        log("RW acertos=%u faltas=%u bytes_livres=%u preparados=%u usados_zerados=%u",
            s.hits.load(),s.misses.load(),s.retained.load(),s.prepared.load(),s.clearedHits.load());
    }
    if (preload && (opt.spatialIO || opt.smart)) log("IMG distancias=%u celulas=%u previstos=%u extras=%u cancelados=%u cache=%u",
        measure::distances.load(),measure::cells.load(),measure::predicted.load(),measure::prepared.load(),cancelled.load(),cacheHits.load());
    if (preload && opt.predict) log("IMG observados_carregados=%u ausentes=%u indefinidos=%u",
        observed.load(),unloaded.load(),noData.load());
    if (preload) log("IMG emitidas=%u concluidas=%u KiB=%u falhas=%u fila_instavel=%u repetidas=%u suspenso=%d",
        submittedIO.load(),finishedIO.load(),kb.load(),failedIO.load(),invalid.load(),suppressed.load(),int(incompatible.load()));
}
void stopEngineJobs() {
    pendingStop=true;
    if(signal) SetEvent(signal);
    if (worker) {
        if (WaitForSingleObject(worker,INFINITE)!=WAIT_OBJECT_0) {
            temporary::active=false;log("Não foi possível aguardar a thread. Cache inativo.");return;
        }
        CloseHandle(worker);worker=nullptr;
    }
    if (pool || preload) reportEngineJobs();
    if (pool) temporary::stopPool();
    {
        temporary::Lock lock;
        temporary::wake=nullptr;
    }
    if(signal) {CloseHandle(signal);signal=nullptr;}
}
}
