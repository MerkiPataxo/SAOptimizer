#include "ahead.hpp"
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
struct Recent {ahead::Region r{}; ULONGLONG time{};};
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
    if (!get(queueSlot,count) || count<=0 || count>26312 || !foreground()) return;
    if (!compatible()) {incompatible=true;return;}
    const auto t=GetTickCount64();
    if (t-windowStart>=1000) {used=0;windowStart=t;}
    if (used>=4*1024*1024) return;
    ahead::Entry head{};
    if (!get(at(firstId),head) || head.prev!=-1) return;
    int index=head.next,previous=firstId;
    unsigned limit=opt.parallel?2u:1u;
    for (int j=0;j<std::min(count,8) && index!=lastId;++j) {
        auto free=std::find_if(lanes.begin(),lanes.begin()+limit,[](const auto& x){return !x.busy;});
        if (free==lanes.begin()+limit || index<0 || index>=26312) return;
        ahead::Entry e{};
        if (!get(at(index),e) || e.prev!=previous || e.state!=2) {++invalid;return;}
        previous=index;index=e.next;
        if (e.img>=8) continue;
        ahead::Archive a{};
        ahead::Region r{};
        if (!get(descriptors+sizeof(a)*e.img,a) || !ahead::plan(e,a,r)) continue;
        if (used+r.bytes>4*1024*1024) continue;
        if (std::any_of(seen.begin(),seen.end(),[&](const Recent& x){return x.r==r && t-x.time<3000;})) {
            ++suppressed;continue;
        }
        HANDLE source{};
        ahead::Entry check{};
        if (!get(fileHandles+r.id*4,source) || !get(at(previous),check) ||
            check.state!=2 || check.img!=e.img || check.sectors!=e.sectors || check.offset!=e.offset) {
            ++invalid;return;
        }
        seen[cursor++%seen.size()]={r,t};
        if (free->open(source,r)) {
            ++submittedIO; used+=r.bytes;
        } else ++failedIO;
    }
}
static unsigned __stdcall run(void*) {
    SetThreadPriority(GetCurrentThread(),THREAD_PRIORITY_BELOW_NORMAL);
    while (!pendingStop.load() && !stop.load()) {
        if (preload && !incompatible.load()) processQueue();
        if (pool && opt.parallel) for (int i=0;i<8 && temporary::prepare();++i) {}
        Sleep(16);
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
bool startEngineJobs() {
    if (!opt.allocator && !opt.asyncIO) {
        if (opt.parallel) log("Parallel sem trabalho. Ative Allocator ou AsyncIO.");
        return false;
    }
    preload=startAhead();
    pool=temporary::start();
    if (!preload && !pool) return false;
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
    return {rw,io,bool(worker && opt.parallel && (rw || io)),
            temporary::stats.hits.load(),finishedIO.load(),temporary::stats.retained.load()};
}
void reportEngineJobs() {
    if (pool && temporary::active && !temporary::owned()) {
        temporary::active=false;
        log("Tabela RenderWare mudou. Suspensão do cache.");
    }
    if (pool) {
        auto& s=temporary::stats;
        log("RW acertos=%u faltas=%u bytes_livres=%u preparados=%u usados_zerados=%u",
            s.hits.load(),s.misses.load(),s.retained.load(),s.prepared.load(),s.clearedHits.load());
    }
    if (preload) log("IMG emitidas=%u concluidas=%u KiB=%u falhas=%u fila_instavel=%u repetidas=%u suspenso=%d",
        submittedIO.load(),finishedIO.load(),kb.load(),failedIO.load(),invalid.load(),suppressed.load(),int(incompatible.load()));
}
void stopEngineJobs() {
    pendingStop=true;
    if (worker) {
        if (WaitForSingleObject(worker,INFINITE)!=WAIT_OBJECT_0) {
            temporary::active=false;log("Não foi possível aguardar a thread. Cache inativo.");return;
        }
        CloseHandle(worker);worker=nullptr;
    }
    if (pool || preload) reportEngineJobs();
    if (pool) temporary::stopPool();
}
}
