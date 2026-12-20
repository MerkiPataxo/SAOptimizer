#include "engine.hpp"
#include "raster.hpp"
#include "planes.hpp"
#include <process.h>

namespace sa::engine {
namespace {
using namespace spatial;
using Routine=void(__cdecl*)();
static DWORD owner{};
static IDirect3DDevice9* device{};
static int64_t hz{},sums[Count]{};
static std::atomic_uint availability{},failures{};
static Profile collected{};
static unsigned frames{},validated{};
static bool scanning{},diverged{},cameraOk{},batchUsed{};
static Job jobs[2];
static Job *work=&jobs[0], *capture=&jobs[1];
static Table memo;
static View view{};
static std::atomic_int state{};
static Kernel kernel{};
static HANDLE worker{},request{};
static std::atomic_bool exitThread{};
static unsigned __stdcall compute(void*) {
    while(WaitForSingleObject(request,INFINITE)==WAIT_OBJECT_0 && !exitThread.load()) {
        if (state.load()==1) {
            work->run(kernel);
            state.store(2);
        }
    }
    return 0;
}
static bool mainThread() {
    return enabled && !quitting && GetCurrentThreadId()==owner;
}
template<Phase P,DWORD Address> void __cdecl timed() {
    auto call=reinterpret_cast<Routine>(Address);
    if (!mainThread()) {call();return;}
    auto t=now();
    call();
    sums[P]+=now()-t;
}
static void __fastcall particles(void* self,void*,void* camera,bool haze) {
    using Fn=void(__thiscall*)(void*,void*,bool);
    auto call=reinterpret_cast<Fn>(0x49E650);
    if(!mainThread()){call(self,camera,haze);return;}
    auto t=now();
    call(self,camera,haze);
    sums[Particles]+=now()-t;
}
static planes::Builder builder;
static int64_t duration[Details]{};
static bool planeCode{};
static std::atomic_bool slower{};
static std::array<BYTE,80> buildBytes{};
static std::array<BYTE,256> setBytes{};
static std::array<BYTE,16> allocBytes{};
template<size_t N>
static bool unchanged(DWORD address,const std::array<BYTE,N>& expected) {
    std::array<BYTE,N> live{};
    return read(reinterpret_cast<const void*>(address),live) && live==expected;
}
static bool originalCode() {
    return unchanged(0x40F590,buildBytes) && unchanged(0x411660,setBytes) &&
        unchanged(0x72F420,allocBytes);
}
static void record(Detail slot,int64_t start) {
    duration[slot]+=now()-start;
    ++collected.calls[slot];
}
static void __fastcall updateFx(void* self,void*,void* cam,float delta) {
    using Fn=void(__thiscall*)(void*,void*,float);
    auto call=reinterpret_cast<Fn>(0x49E640);
    if (!mainThread()) {call(self,cam,delta);return;}
    auto start=now();
    call(self,cam,delta);
    record(FxUpdate,start);
}
template<Detail D,DWORD Address>
static bool __fastcall sector(void* self,void*,int x,int y) {
    using Fn=bool(__thiscall*)(void*,int,int);
    auto call=reinterpret_cast<Fn>(Address);
    if (!mainThread()) return call(self,x,y);
    auto start=now();
    bool result=call(self,x,y);
    record(D,start);
    return result;
}
static void __fastcall buildPlanes(planes::Data* model,void*) {
    auto original=reinterpret_cast<planes::Original>(0x40F590);
    if (!mainThread()) {original(model);return;}
    const auto start=opt.profiler?now():0;
    if (planeActive && model && planes::eligibleCount(model->count) && !originalCode()) {
        failures.fetch_or(16);
        planeActive=false;
    }
    if (!planeActive) original(model);
    else {
        auto result=builder.build(model,original,reinterpret_cast<planes::Allocate>(0x72F420),
            reinterpret_cast<planes::Calculate>(0x411660),now);
        if (result==planes::Result::slower) {
            slower=true;
            planeActive=false;
        }
        if (result==planes::Result::mismatch) {
            planeActive=false;
            failures.fetch_or(8);
        }
        if (opt.profiler) {
            if (result==planes::Result::verified || result==planes::Result::slower) ++collected.checkedModels;
            if (result==planes::Result::split) {
                ++collected.splitModels;
                collected.triangles+=model->count;
            }
        }
    }
    if (opt.profiler) record(Planes,start);
}
static void __cdecl coronas() {
    auto call=reinterpret_cast<Routine>(0x6FAEC0);
    if (!mainThread()) {call();return;}
    spritePass(call,device);
}
constexpr uintptr_t camera=0xB6F028;
template<class T> bool get(uintptr_t p,T& v) {return read(reinterpret_cast<const void*>(p),v);}
static bool getView(View& v) {
    BYTE mirror{};
    return get(camera+0x970,mirror) && !mirror &&
        get(camera+0xA4C,v.transform) && get(camera+0xB24,v.normal) &&
        get(0xC3EFA0,v.nearZ) && get(0xC3EF9C,v.farZ) && get(0xB76870,v.eye) && v.valid();
}
static void startScan() {
    View next{};
    cameraOk=getView(next);
    batchUsed=false;
    if (!cameraOk) {memo.reset();capture->count=0;return;}
    const bool same=!std::memcmp(&next,&view,sizeof view);
    if (!same) memo.reset();
    view=next;
    // O produtor nunca reutiliza a lista que ainda pertence ao auxiliar.
    if (state.load()==1) {capture->count=0;return;}
    const bool submit=!same && capture->count>=64;
    if (submit) {
        std::swap(work,capture);
        work->camera=spatial::planes(view);
        batchUsed=true;
        if (worker) {state.store(1);SetEvent(request);}
        else {work->run(kernel);state.store(2);}
    }
    capture->count=0;
}
static void __cdecl scan() {
    auto real=reinterpret_cast<Routine>(0x554FE0);
    if (!mainThread() || scanning) {real();return;}
    auto t=opt.profiler?now():0;
    if (opt.visibility && !diverged) startScan();
    scanning=true;
    real();
    scanning=false;
    if (opt.profiler) sums[Visibility]+=now()-t;
}
static bool sameCamera() {
    return !*reinterpret_cast<const BYTE*>(camera+0x970) &&
        !std::memcmp(view.transform,reinterpret_cast<void*>(camera+0xA4C),sizeof(view.transform)) &&
        !std::memcmp(view.normal,reinterpret_cast<void*>(camera+0xB24),sizeof(view.normal)) &&
        view.nearZ==*reinterpret_cast<const float*>(0xC3EFA0) &&
        view.farZ==*reinterpret_cast<const float*>(0xC3EF9C);
}
template<class Original>
bool sphereTest(void* self,const Point* point,float radius,Original real) {
    if (!mainThread() || !scanning || !cameraOk || diverged || uintptr_t(self)!=camera ||
        !point || !point->valid() || !(radius>=0 && radius<10000) || !sameCamera()) return real();
    Sphere s{*point,radius};
    ++collected.checks;
    if (capture->count<capture->spheres.size()) capture->spheres[capture->count++]=s;
    if (auto old=memo.get(s)) {++collected.cached;return old->margin<0;}
    const Entry* e=batchUsed && state.load()==2 ? work->table.get(s):nullptr;
    const bool certain=e && std::abs(e->margin)>.25f && std::isfinite(e->margin) &&
        e->distance>=0 && e->distance<1.e9f;
    bool visible;
    if (certain && validated>=512 && (collected.checks&63)!=0) {
        visible=e->margin<0;
        ++collected.cached;
    } else {
        visible=real();
        if (certain) {
            if (visible!=(e->margin<0)) {diverged=true;failures.fetch_or(1);return visible;}
            ++validated;
        }
    }
    memo.put({s,visible?-1.f:1.f,e?e->distance:0.f});
    return visible;
}
static bool __fastcall sphere2(void* self,void*,const Point* p,float r) {
    using Fn=bool(__thiscall*)(void*,const Point*,float);
    return sphereTest(self,p,r,[&] {return reinterpret_cast<Fn>(0x420D40)(self,p,r);});
}
static bool __fastcall sphere3(void* self,void*,const Point* p,float r,void* matrix) {
    using Fn=bool(__thiscall*)(void*,const Point*,float,void*);
    auto call=[&] {return reinterpret_cast<Fn>(0x420C40)(self,p,r,matrix);};
    return uintptr_t(matrix)==camera+0xA4C?sphereTest(self,p,r,call):call();
}
template<DWORD target> int __cdecl classify(void* entity,float* distance) {
    using Fn=int(__cdecl*)(void*,float*);
    auto result=reinterpret_cast<Fn>(target)(entity,distance);
    if (result==3 && mainThread() && entity && distance) {
        auto ptr=reinterpret_cast<uintptr_t>(entity);
        uint16_t id{};DWORD matrix{};Point p{};
        if (get(ptr+0x22,id) && get(ptr+0x14,matrix) && get(matrix?matrix+0x30:ptr+4,p)) {
            note(id,p,*distance);
        }
    }
    return result;
}

struct Call {
    DWORD address{},target{},replacement{};
    bool applied{};
};
static std::array<Call,20> calls;
static unsigned entries{};
static std::atomic_uint activeCalls{};
static bool planned{},lists{};
static bool replayed{};
static bool validCall(DWORD at,DWORD target) {
    std::array<BYTE,5> bytes{};
    DWORD rel{};
    if (!get(at,bytes) || bytes[0]!=0xe8) return false;
    std::memcpy(&rel,bytes.data()+1,4);
    return at+5+rel==target;
}
static DWORD findSite(const BYTE* image,DWORD lo,DWORD hi,DWORD target) {
    // Só chamadas diretas nas rotinas indicadas do executável US. Recusa ambiguidades.
    DWORD site{};
    for(DWORD i=lo;i+5<=hi;++i) {
        const BYTE* p=image+(i-0x400000);
        if (*p!=0xe8) continue;
        DWORD rel{};std::memcpy(&rel,p+1,4);
        if (i+5+rel!=target) continue;
        if (site) return 0;
        site=i;
    }
    return site && validCall(site,target)?site:0;
}
template<size_t N> static bool intact(const BYTE* image,DWORD target) {
    std::array<BYTE,N> disk{},live{};
    return read(image+(target-0x400000),disk) && get(target,live) &&
        live==disk && live[0]!=0xe9 && live[0]!=0xeb && live[0]!=0xcc && live[0]!=0;
}
static bool checkPlanes(const BYTE* image) {
    DWORD_PTR process{},system{};
    return GetProcessAffinityMask(GetCurrentProcess(),&process,&system) && (process&(process-1)) &&
        read(image+0xF590,buildBytes) && read(image+0x11660,setBytes) &&
        read(image+0x32F420,allocBytes) &&
        intact<80>(image,0x40F590) && intact<256>(image,0x411660) && intact<16>(image,0x72F420) &&
        findSite(image,0x40F590,0x40F5E0,0x72F420) && findSite(image,0x40F590,0x40F5E0,0x411660);
}
static bool originalParticleRoute(const BYTE* image) {
    fx::Code head{},bridge{},disk{};
    return get(fx::entry,head) && get(fx::bridge,bridge) &&
        read(image+(fx::bridge-0x400000),disk) && bridge==disk &&
        fx::originalRoute(head,bridge) && intact<24>(image,fx::render);
}
static void locate(const BYTE* image,DWORD lo,DWORD hi,DWORD target,void* replacement) {
    const DWORD site=findSite(image,lo,hi,target);
    if (!site || entries==calls.size()) return;
    std::array<BYTE,12> live{};
    if (!get(target,live) || std::memcmp(live.data(),image+(target-0x400000),live.size()) ||
        live[0]==0xeb || live[0]==0xcc || live[0]==0x00) return;
    if (live[0]==0xe9 && (target!=fx::entry || !originalParticleRoute(image))) return;
    calls[entries++]={site,target,DWORD(uintptr_t(replacement)),false};
}
static bool setCall(Call& c,bool install) {
    const auto from=install?c.target:c.replacement,to=install?c.replacement:c.target;
    if (!validCall(c.address,from)) return false;
    auto ptr=reinterpret_cast<BYTE*>(c.address+1);
    MEMORY_BASIC_INFORMATION info{};
    DWORD old{},ignored{};
    if (!VirtualQuery(ptr,&info,sizeof info) || info.AllocationBase!=GetModuleHandleW(nullptr) ||
        uintptr_t(ptr)+4>uintptr_t(info.BaseAddress)+info.RegionSize ||
        !(info.Protect&(PAGE_EXECUTE_READ|PAGE_EXECUTE_WRITECOPY|PAGE_EXECUTE_READWRITE)) ||
        !VirtualProtect(ptr,4,PAGE_EXECUTE_READWRITE,&old)) return false;
    const auto displacement=to-(c.address+5);
    if (validCall(c.address,from)) {
        bool changed=true;
        if (c.address==raster::site) {
            const auto expected=from-(c.address+5);
            changed=DWORD(InterlockedCompareExchange(reinterpret_cast<LONG*>(ptr),
                LONG(displacement),LONG(expected)))==expected;
        } else std::memcpy(ptr,&displacement,4);
        if (changed) {
            FlushInstructionCache(GetCurrentProcess(),ptr,4);
            c.applied=install;
        }
    }
    if (!VirtualProtect(ptr,4,old,&ignored)) failures.fetch_or(2);
    return c.applied==install;
}
static void activate() {
    unsigned mask=0;
    for(unsigned i=0;i<entries;++i) {
        auto& c=calls[i];
        if(!setCall(c,true)) continue;
        ++activeCalls;
        switch(c.target) {
        case 0x5556E0:mask|=1<<List;break;
        case 0x554FE0:mask|=1<<Visibility;break;
        case 0x40E670:mask|=1<<Streaming;break;
        case 0x5684A0:mask|=1<<World;break;
        case 0x49E650:mask|=1<<Particles;break;
        case 0x53DF40:mask|=1<<Scene;break;
        case 0x420C40:case 0x420D40:mask|=64;break;
        case 0x554230:case 0x554650:mask|=128;break;
        case 0x6FAEC0:mask|=256;break;
        case 0x49E640:mask|=1024<<FxUpdate;break;
        case 0x54BA60:mask|=1024<<Sectors;break;
        case 0x546670:mask|=1024<<Shift;break;
        case 0x40F590:
            mask|=1024<<Planes;
            planeActive=planeCode && builder.open();
            break;
        }
    }
    if ((mask&66)!=66) parallelVisibility=false;
    availability=mask;
    restored=activeCalls.load()==0;
}
}
static Call rasterCall;
bool installRaster(void* replacement) {
    wchar_t path[MAX_PATH]{};
    const auto n=GetModuleFileNameW(nullptr,path,MAX_PATH);
    if (!n || n>=MAX_PATH || !replacement || rasterCall.applied) return false;
    HANDLE file=CreateFileW(path,GENERIC_READ,FILE_SHARE_READ|FILE_SHARE_DELETE,nullptr,OPEN_EXISTING,0,nullptr);
    if (file==INVALID_HANDLE_VALUE) return false;
    HANDLE map=CreateFileMappingW(file,nullptr,PAGE_READONLY|SEC_IMAGE_NO_EXECUTE,0,0,nullptr);
    CloseHandle(file);
    if (!map) return false;
    auto image=static_cast<const BYTE*>(MapViewOfFile(map,FILE_MAP_READ,0,0,0));
    CloseHandle(map);
    if (!image) return false;
    raster::Code disk{},live{},routine{},current{};
    const bool ok=read(image+(raster::site-0x400000),disk) && get(raster::site,live) &&
        read(image+(raster::target-0x400000),routine) && get(raster::target,current) &&
        raster::compatible(disk,live,routine,current);
    UnmapViewOfFile(image);
    if (!ok) return false;
    rasterCall={raster::site,raster::target,DWORD(uintptr_t(replacement)),false};
    return setCall(rasterCall,true);
}
void removeRaster() {
    if (rasterCall.applied && !setCall(rasterCall,false))
        log("RenderWare: chamada de exibição mudou. Preservada a alteração externa.");
}
void prepare() {
    if (!opt.engine()) return;
    LARGE_INTEGER f{};if(!QueryPerformanceFrequency(&f)) return;
    hz=f.QuadPart;
    wchar_t path[MAX_PATH]{};
    auto n=GetModuleFileNameW(nullptr,path,MAX_PATH);
    if (!n || n>=MAX_PATH) return;
    HANDLE file=CreateFileW(path,GENERIC_READ,FILE_SHARE_READ|FILE_SHARE_DELETE,nullptr,OPEN_EXISTING,0,nullptr);
    if(file==INVALID_HANDLE_VALUE) return;
    HANDLE map=CreateFileMappingW(file,nullptr,PAGE_READONLY|SEC_IMAGE_NO_EXECUTE,0,0,nullptr);
    CloseHandle(file);
    if (!map) return;
    auto image=static_cast<const BYTE*>(MapViewOfFile(map,FILE_MAP_READ,0,0,0));
    CloseHandle(map);
    if (!image) return;
    IMAGE_DOS_HEADER dos{};IMAGE_NT_HEADERS32 nt{};
    bool valid=read(image,dos) && dos.e_lfanew>0 && dos.e_lfanew<65536 &&
        read(image+dos.e_lfanew,nt) && nt.OptionalHeader.SizeOfImage>=0x810000;
    MEMORY_BASIC_INFORMATION m{};
    if (!valid || !VirtualQuery(image+0x20800,&m,sizeof m) || m.State!=MEM_COMMIT ||
        !(m.Protect&(PAGE_READONLY|PAGE_EXECUTE_READ|PAGE_READWRITE|PAGE_WRITECOPY|PAGE_EXECUTE_WRITECOPY)) ||
        uintptr_t(m.BaseAddress)+m.RegionSize<uintptr_t(image)+0x2fb630) {
        UnmapViewOfFile(image);log("Layout do código da engine não confirmado.");return;
    }
    if(opt.profiler) {
        locate(image,0x53E920,0x53EABA,0x5556E0,(void*)&timed<List,0x5556E0>);
        locate(image,0x53E920,0x53EBB6,0x53DF40,(void*)&timed<Scene,0x53DF40>);
        locate(image,0x53BEE0,0x53C500,0x40E670,(void*)&timed<Streaming,0x40E670>);
        locate(image,0x53BEE0,0x53C500,0x5684A0,(void*)&timed<World,0x5684A0>);
        const auto before=entries;
        locate(image,0x53E170,0x53E230,fx::entry,(void*)&particles);
        if (before==entries) log("Profiler: desenho de partículas não confirmado. FX DRAW indisponível.");
    }
    if (opt.profiler) {
        locate(image,0x53BEE0,0x53C500,0x49E640,(void*)&updateFx);
        locate(image,0x54D920,0x54DAB0,0x54BA60,(void*)&sector<Sectors,0x54BA60>);
        locate(image,0x54DB10,0x54DEC0,0x546670,(void*)&sector<Shift,0x546670>);
    }
    planeCode=opt.collision && checkPlanes(image);
    if (opt.profiler || planeCode) locate(image,0x416330,0x416400,0x40F590,(void*)&buildPlanes);
    if (opt.profiler || opt.visibility) locate(image,0x5556E0,0x555900,0x554FE0,(void*)&scan);
    if (opt.visibility) {
        locate(image,0x534540,0x5345D0,0x420D40,(void*)&sphere2);
        // As duas verificações de câmera usam a mesma sobrecarga no executável 00424570.
        locate(image,0x534540,0x5345A0,0x420C40,(void*)&sphere3);
        locate(image,0x5345A0,0x5345D0,0x420C40,(void*)&sphere3);
        kernel=select(opt.simd);
        SYSTEM_INFO sys{};GetSystemInfo(&sys);
        if (opt.parallel && sys.dwNumberOfProcessors>1) {
            request=CreateEventW(nullptr,FALSE,FALSE,nullptr);
            if (request) worker=reinterpret_cast<HANDLE>(_beginthreadex(nullptr,0,compute,nullptr,0,nullptr));
        }
        parallelVisibility=worker!=nullptr;
        log("Visibilidade: %s auxiliar=%d",kernel==avx?"AVX2":kernel==sse?"SSE2":"escalar",int(worker!=nullptr));
    }
    if (opt.predict) {
        locate(image,0x554840,0x554B10,0x554230,(void*)&classify<0x554230>);
        locate(image,0x554B10,0x554C60,0x554650,(void*)&classify<0x554650>);
    }
    if (opt.batches) locate(image,0x53E170,0x53E230,0x6FAEC0,(void*)&coronas);
    UnmapViewOfFile(image);
    if (opt.instances) spriteInit();
    lists=opt.profiler && hasReference(0xB76844) && hasReference(0xB76840);
    planned=true;
    log("Engine: pontos confirmados=%u. Ativação no próximo quadro.",entries);
}
void frame(IDirect3DDevice9* d) {
    if (!planned || !opt.engine()) return;
    if (!owner) {owner=GetCurrentThreadId();device=d;}
    if (owner!=GetCurrentThreadId()) return;
    if (quitting || stop) {
        if (!restored) {
            for(auto& c:calls) if (c.applied && !setCall(c,false)) failures.fetch_or(4);
            planeActive=false;builder.close();
            spriteReset();restored=true;
        }
        return;
    }
    if (!replayed) {replayed=true;activate();return;}
    if (!opt.profiler) return;
    collected.valid=availability.load();
    if (lists) {
        int visible{},lod{};
        if (get(0xB76844,visible) && get(0xB76840,lod) &&
            visible>=0 && visible<=100000 && lod>=0 && lod<=100000) {
            collected.objects+=unsigned(visible+lod);collected.valid|=512;
        }
    }
    if (++frames<30) return;
    for(unsigned i=0;i<Count;++i) {
        collected.ms[i]=(1000.*sums[i])/double(hz)/frames;
        sums[i]=0;
    }
    for(unsigned i=0;i<Details;++i) {
        collected.detail[i]=(1000.*duration[i])/double(hz)/frames;
        duration[i]=0;
    }
    collected.planeWorker=planeActive;
    collected.draws=drawCount.exchange(0)/frames;
    collected.groups=groupCount.exchange(0);
    collected.instances=instanceCount.exchange(0);
    collected.objects/=frames;
    AcquireSRWLockExclusive(&reportLock);latest=collected;ReleaseSRWLockExclusive(&reportLock);
    profileReady=true;frames=0;collected={};
}
void report() {
    static unsigned last=~0u;
    const auto a=availability.load();
    if (last!=a) {
        log("Engine: lista=%d visibilidade=%d streaming=%d mundo=%d particulas=%d cena=%d esferas=%d previsao=%d luzes=%d",
            !!(a&1),!!(a&2),!!(a&4),!!(a&8),!!(a&16),!!(a&32),!!(a&64),!!(a&128),!!(a&256));
        log("Motor: fx=%d setores=%d deslocamento=%d planos=%d paralelo=%d",
            !!(a&1024),!!(a&2048),!!(a&4096),!!(a&8192),int(planeActive.load()));
        last=a;
    }
    if (slower.exchange(false)) log("Planos: custo do paralelo sem vantagem. Cálculo original restaurado.");
    if (unsigned err=failures.exchange(0)) log("Engine: divergência=%u. Confira as integrações.",err);
    Profile p{};
    if (opt.profiler && opt.log && snapshot(p)) {
        log("CPU ms lista=%.3f scan=%.3f streaming=%.3f mundo=%.3f particulas=%.3f cena=%.3f validos=%u objetos=%u draws=%u reuso=%u/%u lotes=%u instancias=%u",
            p.ms[List],p.ms[Visibility],p.ms[Streaming],p.ms[World],p.ms[Particles],p.ms[Scene],
            p.valid,p.objects,p.draws,p.cached,p.checks,p.groups,p.instances);
        log("Motor ms/quadro fx=%.3f setores=%.3f deslocamento=%.3f planos=%.3f conferidos=%u divididos=%u triangulos=%u paralelo=%d",
            p.detail[FxUpdate],p.detail[Sectors],p.detail[Shift],p.detail[Planes],
            p.checkedModels,p.splitModels,p.triangles,int(p.planeWorker));
    }
}
void reset() {if (opt.batches) spriteReset();}
void finish() {
    quitting=true;
    if (!opt.engine()) return;
    for(unsigned i=0;i<100 && !restored;++i) Sleep(10);
    if (!restored) log("Sem quadro para restaurar a engine. Chamadas inativas até reiniciar.");
    if (worker) {
        exitThread=true;SetEvent(request);
        WaitForSingleObject(worker,INFINITE);CloseHandle(worker);
    }
    parallelVisibility=false;
    if (request && restored) CloseHandle(request);
}
}
