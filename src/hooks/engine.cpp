#include "engine.hpp"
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
        work->camera=planes(view);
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
static std::array<Call,16> calls;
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
static void locate(const BYTE* image,DWORD lo,DWORD hi,DWORD target,void* replacement) {
    // Só chamadas diretas nas rotinas indicadas do executável US. Recusa ambiguidades.
    DWORD site{};
    for(DWORD i=lo;i+5<=hi;++i) {
        const BYTE* p=image+(i-0x400000);
        if (*p!=0xe8) continue;
        DWORD rel{};std::memcpy(&rel,p+1,4);
        if (i+5+rel!=target) continue;
        if (site) return;
        site=i;
    }
    if (!site || !validCall(site,target) || entries==calls.size()) return;
    std::array<BYTE,12> live{};
    if (!get(target,live) || std::memcmp(live.data(),image+(target-0x400000),live.size()) ||
        live[0]==0xe9 || live[0]==0xcc || live[0]==0x00) return;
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
        std::memcpy(ptr,&displacement,4);
        FlushInstructionCache(GetCurrentProcess(),ptr,4);
        c.applied=install;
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
        }
    }
    if ((mask&66)!=66) parallelVisibility=false;
    availability=mask;
    restored=activeCalls.load()==0;
}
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
        locate(image,0x53E170,0x53E230,0x49E650,(void*)&particles);
    }
    if (opt.profiler || opt.visibility) locate(image,0x5556E0,0x555900,0x554FE0,(void*)&scan);
    if (opt.visibility) {
        locate(image,0x534540,0x5345D0,0x420D40,(void*)&sphere2);
        locate(image,0x534540,0x5345D0,0x420C40,(void*)&sphere3);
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
        last=a;
    }
    if (unsigned err=failures.exchange(0)) log("Engine: divergência=%u. Confira as integrações.",err);
    Profile p{};
    if (opt.profiler && opt.log && snapshot(p))
        log("CPU ms lista=%.3f scan=%.3f streaming=%.3f mundo=%.3f particulas=%.3f cena=%.3f validos=%u objetos=%u draws=%u reuso=%u/%u lotes=%u instancias=%u",
            p.ms[List],p.ms[Visibility],p.ms[Streaming],p.ms[World],p.ms[Particles],p.ms[Scene],
            p.valid,p.objects,p.draws,p.cached,p.checks,p.groups,p.instances);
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
