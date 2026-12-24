#include "plugin.hpp"
#include "measure.hpp"
#include "engine.hpp"
#include "raster.hpp"
#include <cstring>
#include <cwchar>
#include <mutex>

namespace sa {
using Device=IDirect3DDevice9;
static Device* target{};
static void** table{};
static std::recursive_mutex render;
static std::atomic_bool contention{};
static std::atomic_bool resetActive{};
static bool blockActive=false;
static std::array<void*,119> original{};
static std::array<void*,119> installed{};
static DWORD owner{};
static bool ready=false, recording=true, allowFilter=false;
static thread_local bool busy=false;
struct Guard {
    Guard(){ busy=true; }
    ~Guard(){ busy=false; }
};

template<unsigned N,typename F> F next() noexcept {
    return reinterpret_cast<F>(original[N]);
}
struct Key {
    unsigned slot{};
    uintptr_t a{},b{},c{},d{};
    bool operator==(const Key&) const =default;
};
static Key last{};
static void invalidate() noexcept {
    if (opt.overlay) hudInvalidate();
    last={}; ready=false; recording=true; invalidateClock();
}
static bool matches(Device* d) noexcept {
    return enabled.load(std::memory_order_acquire) && d==target && !busy;
}

static HRESULT WINAPI present(Device* d,const RECT* a,const RECT* b,HWND w,const RGNDATA* region) {
    auto real=next<17,decltype(&present)>();
    if (!matches(d)) return real(d,a,b,w,region);
    if (measure::bench.stage!=measure::Running && !measure::bench.request && !opt.engine() && opt.overlay && !opt.stats && !opt.cache && !opt.fps && hudIdle.load() && canSkipOverlayPoll())
        return real(d,a,b,w,region);
    std::unique_lock lock(render,std::try_to_lock);
    if (!lock || resetActive.load()) {
        contention.store(true);
        return real(d,a,b,w,region);
    }
    Guard guard;
    if (!enabled || (owner && owner!=GetCurrentThreadId())) return real(d,a,b,w,region);
    if (engine::quitting || stop) {
        invalidate();
        if (opt.engine()) engine::frame(d);
        return real(d,a,b,w,region);
    }
    if (!foreground()) {
        invalidate(); return real(d,a,b,w,region);
    }
    if (!owner) {
        owner=GetCurrentThreadId();
        D3DDEVICE_CREATION_PARAMETERS p{};
        allowFilter=opt.cache && SUCCEEDED(d->GetCreationParameters(&p)) &&
            !(p.BehaviorFlags&(D3DCREATE_MULTITHREADED|D3DCREATE_PUREDEVICE));
    }
    last={};
    if (opt.engine() && (!contention || engine::quitting)) engine::frame(d);
    if (opt.overlay && !contention && !blockActive) {
        registerCommand(d);
        hudDraw(d);
    }
    const auto start=opt.stats ? now() : 0;
    if (ready) pace();
    const auto before=opt.stats ? now() : 0;
    const auto hr=real(d,a,b,w,region);
    const auto end=now();
    if (hr!=D3D_OK) { ++lost; invalidate(); }
    else {
        if (opt.overlay && !contention) hudFrame(end);
        submitted(start,before,end);
        if (!ready && !blockActive) recording=false;
        ready=true;
    }
    return hr;
}
static HRESULT WINAPI reset(Device* d,D3DPRESENT_PARAMETERS* p) {
    auto real=next<16,decltype(&reset)>();
    if (!matches(d)) return real(d,p);
    resetActive.store(true);
    ++resets;
    {
        std::unique_lock lock(render,std::try_to_lock);
        if (lock) {engine::reset();invalidate();}
        else contention.store(true);
    }
    const auto hr=real(d,p);
    if (hr==D3D_OK) {
        std::unique_lock lock(render,std::try_to_lock);
        if (lock && (!owner || owner==GetCurrentThreadId())) {
            blockActive=false;
            // Depois de uma disputa, retomar o painel sem reativar o filtro de estados.
            if (contention.exchange(false)) allowFilter=false;
        }
    }
    resetActive.store(false);
    return hr;
}
static HRESULT WINAPI begin(Device* d) {
    auto real=next<60,decltype(&begin)>();
    if (!matches(d)) return real(d);
    std::unique_lock lock(render,std::try_to_lock);
    if (!lock) { contention.store(true); return real(d); }
    last={};
    const auto hr=real(d);
    if (hr==D3D_OK) {recording=true;blockActive=true;}
    return hr;
}
static HRESULT WINAPI finish(Device* d,IDirect3DStateBlock9** out) {
    auto real=next<61,decltype(&finish)>();
    if (!matches(d)) return real(d,out);
    std::unique_lock lock(render,std::try_to_lock);
    if (!lock) { contention.store(true); return real(d,out); }
    last={};
    const auto hr=real(d,out);
    if (hr==D3D_OK) { recording=false; blockActive=false; }
    return hr;
}

// Só considera duplicatas adjacentes. Apply, desenho UP e outros plugins podem
// mudar o dispositivo sem passar pelos setters observados. Sempre conferir.
template<typename Test,typename Call>
static HRESULT filter(Device* d,Key key,Test same,Call call) {
    if (!matches(d) || engine::drawing) return call();
    std::unique_lock lock(render,std::try_to_lock);
    if (!lock) { contention.store(true); return call(); }
    Guard guard;
    if (owner && owner!=GetCurrentThreadId()) contention.store(true);
    if (!enabled || !ready || recording || !allowFilter || contention.load() || resetActive.load()) {
        last={}; return call();
    }
    static unsigned probes{},useful{},cooldown{};
    if (cooldown) {
        --cooldown;
    } else if (key==last) {
        if (++probes==513) {
            if (useful<32) cooldown=8192;
            probes=1;useful=0;
        }
        ++checked;
        if (same() && d->TestCooperativeLevel()==D3D_OK) { ++skipped; ++useful; return D3D_OK; }
    }
    const auto hr=call();
    last=hr==D3D_OK ? key : Key{};
    if (hr==D3DERR_DEVICELOST || hr==D3DERR_DEVICENOTRESET) invalidate();
    return hr;
}

static HRESULT WINAPI state(Device* d,D3DRENDERSTATETYPE k,DWORD v) {
    auto f=next<57,decltype(&state)>();
    const auto pass=[&]{return f(d,k,v);};
    switch(k) {
    case D3DRS_ZENABLE: case D3DRS_ZWRITEENABLE: case D3DRS_CULLMODE:
    case D3DRS_ALPHABLENDENABLE: case D3DRS_SRCBLEND: case D3DRS_DESTBLEND:
    case D3DRS_ALPHATESTENABLE: case D3DRS_FOGENABLE: case D3DRS_LIGHTING:
        return filter(d,{57,unsigned(k),v},[&]{DWORD a{}; return d->GetRenderState(k,&a)==D3D_OK && a==v;},pass);
    default: return pass();
    }
}
static HRESULT WINAPI sampler(Device* d,DWORD n,D3DSAMPLERSTATETYPE k,DWORD v) {
    auto f=next<69,decltype(&sampler)>();
    return filter(d,{69,n,unsigned(k),v},[&]{DWORD a{}; return d->GetSamplerState(n,k,&a)==D3D_OK && a==v;},
        [&]{return f(d,n,k,v);});
}
static HRESULT WINAPI stage(Device* d,DWORD n,D3DTEXTURESTAGESTATETYPE k,DWORD v) {
    auto f=next<67,decltype(&stage)>();
    return filter(d,{67,n,unsigned(k),v},[&]{DWORD a{}; return d->GetTextureStageState(n,k,&a)==D3D_OK && a==v;},
        [&]{return f(d,n,k,v);});
}
template<typename T,typename Getter>
static bool equalObject(T* requested,Getter get) {
    T* value=nullptr;
    if (get(&value)!=D3D_OK) return false;
    const bool equal=requested==value;
    if (value) value->Release();
    return equal;
}
static HRESULT WINAPI texture(Device* d,DWORD n,IDirect3DBaseTexture9* value) {
    auto f=next<65,decltype(&texture)>();
    return filter(d,{65,n,uintptr_t(value)},[&]{return equalObject(value,[&](auto p){return d->GetTexture(n,p);});},
        [&]{return f(d,n,value);});
}
template<unsigned Slot,typename T,auto Getter>
static HRESULT WINAPI object(Device* d,T* value) {
    using Fn=HRESULT (WINAPI*)(Device*,T*);
    auto f=next<Slot,Fn>();
    return filter(d,{Slot,uintptr_t(value)},[&]{return equalObject(value,[&](auto p){return (d->*Getter)(p);});},
        [&]{return f(d,value);});
}
static HRESULT WINAPI stream(Device* d,UINT n,IDirect3DVertexBuffer9* value,UINT offset,UINT stride) {
    auto f=next<100,decltype(&stream)>();
    return filter(d,{100,n,uintptr_t(value),offset,stride},[&]{
        UINT o{},s{};
        return equalObject(value,[&](auto p){return d->GetStreamSource(n,p,&o,&s);}) && o==offset && s==stride;
    },[&]{return f(d,n,value,offset,stride);});
}
static HRESULT WINAPI fvf(Device* d,DWORD value) {
    auto f=next<89,decltype(&fvf)>();
    return filter(d,{89,value},[&]{DWORD a{}; return value && d->GetFVF(&a)==D3D_OK && a==value;},
        [&]{return f(d,value);});
}

static inline void countDraw(Device* d) {
    if (matches(d)) engine::drawCount.fetch_add(1,std::memory_order_relaxed);
}
static HRESULT WINAPI drawPlain(Device* d,D3DPRIMITIVETYPE k,UINT from,UINT n) {
    countDraw(d);return next<81,decltype(&drawPlain)>()(d,k,from,n);
}
static HRESULT WINAPI drawIndices(Device* d,D3DPRIMITIVETYPE k,INT base,UINT min,UINT size,UINT start,UINT n) {
    countDraw(d);return next<82,decltype(&drawIndices)>()(d,k,base,min,size,start,n);
}
static HRESULT WINAPI drawUP(Device* d,D3DPRIMITIVETYPE k,UINT n,const void* ptr,UINT stride) {
    countDraw(d);return next<83,decltype(&drawUP)>()(d,k,n,ptr,stride);
}
static HRESULT WINAPI drawIndicesUP(Device* d,D3DPRIMITIVETYPE k,UINT min,UINT size,UINT n,
                                     const void* indices,D3DFORMAT format,const void* vertices,UINT stride) {
    countDraw(d);return next<84,decltype(&drawIndicesUP)>()(d,k,min,size,n,indices,format,vertices,stride);
}
static bool wanted(unsigned index) {
    if (index>=81 && index<=84) return opt.profiler;
    return index<=17 || opt.cache;
}
struct Binding { unsigned slot; void* fn; };
static const Binding bindings[]={
    {16,reinterpret_cast<void*>(&reset)}, {17,reinterpret_cast<void*>(&present)},
    {60,reinterpret_cast<void*>(&begin)}, {61,reinterpret_cast<void*>(&finish)},
    {57,reinterpret_cast<void*>(&state)}, {65,reinterpret_cast<void*>(&texture)},
    {67,reinterpret_cast<void*>(&stage)}, {69,reinterpret_cast<void*>(&sampler)},
    {81,reinterpret_cast<void*>(&drawPlain)},{82,reinterpret_cast<void*>(&drawIndices)},
    {83,reinterpret_cast<void*>(&drawUP)},{84,reinterpret_cast<void*>(&drawIndicesUP)},
    {87,reinterpret_cast<void*>(&object<87,IDirect3DVertexDeclaration9,&Device::GetVertexDeclaration>)},
    {89,reinterpret_cast<void*>(&fvf)},
    {92,reinterpret_cast<void*>(&object<92,IDirect3DVertexShader9,&Device::GetVertexShader>)},
    {100,reinterpret_cast<void*>(&stream)},
    {104,reinterpret_cast<void*>(&object<104,IDirect3DIndexBuffer9,&Device::GetIndices>)},
    {107,reinterpret_cast<void*>(&object<107,IDirect3DPixelShader9,&Device::GetPixelShader>)}
};

// A tabela pertence à imagem do D3D9. Nunca editar heaps, código ou tabelas de proxies.
static bool replace(unsigned slot,void* expected,void* desired) {
    DWORD old=0,ignored=0;
    if (!VirtualProtect(table+slot,sizeof(void*),PAGE_READWRITE,&old)) return false;
    const auto prev=InterlockedCompareExchangePointer(table+slot,desired,expected);
    if (!VirtualProtect(table+slot,sizeof(void*),old,&ignored))
        log("Falha ao restaurar proteção no slot %u. Erro %lu.",slot,GetLastError());
    return prev==expected;
}
void removeHooks() {
    enabled.store(false,std::memory_order_release);
    if (rasterMode) engine::removeRaster();
    for (auto b:bindings) {
        if (!installed[b.slot]) continue;
        if (!replace(b.slot,installed[b.slot],original[b.slot]))
            log("Slot %u mudou ou está protegido. Mantida a cadeia atual.",b.slot);
        installed[b.slot]=nullptr;
    }
}
static bool nativeTable(HMODULE sys,const wchar_t* path) {
    MEMORY_BASIC_INFORMATION info{};
    if (!VirtualQuery(table,&info,sizeof info) || info.AllocationBase!=sys ||
        (info.Protect!=PAGE_READONLY && info.Protect!=PAGE_READWRITE) ||
        uintptr_t(table)%4 || uintptr_t(table)+sizeof original>uintptr_t(info.BaseAddress)+info.RegionSize ||
        !readAt(table,original.data(),sizeof original)) {
        log("D3D9: tabela fora da imagem ou da região de dados esperada. Nativa=%d proteção=%lx.",
            int(info.AllocationBase==sys),info.Protect);
        return false;
    }
    HANDLE file=CreateFileW(path,GENERIC_READ,FILE_SHARE_READ|FILE_SHARE_DELETE,nullptr,OPEN_EXISTING,0,nullptr);
    if (file==INVALID_HANDLE_VALUE) {log("D3D9: falha ao ler a referência (%lu).",GetLastError());return false;}
    HANDLE image=CreateFileMappingW(file,nullptr,PAGE_READONLY|SEC_IMAGE_NO_EXECUTE,0,0,nullptr);
    CloseHandle(file);
    if (!image) {log("D3D9: falha ao mapear a referência.");return false;}
    auto clean=static_cast<const BYTE*>(MapViewOfFile(image,FILE_MAP_READ,0,0,0));
    CloseHandle(image);
    if (!clean) {log("D3D9: referência indisponível.");return false;}
    bool ok=true;
    for (auto b:bindings) {
        if (!wanted(b.slot)) continue;
        auto p=original[b.slot];
        std::array<BYTE,12> actual{},expected{};
        const auto offset=uintptr_t(p)-uintptr_t(sys);
        const auto slotRva=uintptr_t(table+b.slot)-uintptr_t(sys);
        DWORD cleanPtr=0;
        IMAGE_DOS_HEADER dos{};
        IMAGE_NT_HEADERS32 nt{};
        if (!VirtualQuery(p,&info,sizeof info) || info.AllocationBase!=sys ||
            !(info.Protect&(PAGE_EXECUTE_READ|PAGE_EXECUTE_WRITECOPY)) ||
            !read(clean,dos) || !read(clean+dos.e_lfanew,nt) ||
            slotRva+4>nt.OptionalHeader.SizeOfImage || offset+12>nt.OptionalHeader.SizeOfImage ||
            !read(clean+slotRva,cleanPtr) ||
            (cleanPtr-nt.OptionalHeader.ImageBase!=offset && cleanPtr-uintptr_t(clean)!=offset &&
             cleanPtr-uintptr_t(sys)!=offset) ||
            !readAt(p,actual.data(),actual.size()) || !readAt(clean+offset,expected.data(),expected.size()) ||
            actual!=expected) {
            log("Assinatura de D3D9 divergente no slot %u. Sem desvio.",b.slot);
            ok=false; break;
        }
    }
    if (!UnmapViewOfFile(clean)) log("Falha ao fechar imagem de referência.");
    return ok;
}

bool deviceCurrent() noexcept {
    Device* d=nullptr;
    void** v=nullptr;
    return read(reinterpret_cast<const void*>(deviceSlot),d) && d==target &&
           read(d,v) && v==table;
}
using ShowRaster=void*(__cdecl*)(void*,void*,DWORD);
static bool checkedDevice(Device* d) {
    D3DDEVICE_CREATION_PARAMETERS params{};
    DWORD pid{};
    return SUCCEEDED(d->GetCreationParameters(&params)) && params.hFocusWindow &&
        GetWindowThreadProcessId(params.hFocusWindow,&pid) && pid==GetCurrentProcessId();
}

template<class Show>
static void* submitRaster(void* rasterPtr,Show show) {
    if (!enabled.load(std::memory_order_acquire) || busy || !rasterPtr) return show();
    if (measure::bench.stage!=measure::Running && !measure::bench.request && !opt.engine() && opt.overlay && !opt.stats && !opt.fps && hudIdle && canSkipOverlayPoll() &&
        !stop && !engine::quitting) return show();
    std::unique_lock lock(render,std::try_to_lock);
    if (!lock || !enabled || (owner && owner!=GetCurrentThreadId()) || !deviceCurrent()) return show();
    Guard guard;
    int64_t start{},before{};
    return raster::submit([&] {
        if (engine::quitting || stop) {
            invalidate();
            if (opt.engine()) engine::frame(target);
            return false;
        }
        if (!foreground()) {invalidate();return false;}
        if (!owner) {
            if (!checkedDevice(target)) {
                log("RenderWare: dispositivo sem janela do processo. Painel suspenso.");
                stop=true;
                return false;
            }
            owner=GetCurrentThreadId();
            log("RenderWare: primeiro quadro confirmado.");
        }
        if (opt.engine()) engine::frame(target);
        if (opt.overlay) {
            registerCommand(target);
            hudDraw(target);
        }
        start=opt.stats?now():0;
        if (ready) pace();
        before=opt.stats?now():0;
        return true;
    },show,[&](bool ok) {
        if (!ok) {++lost;invalidate();return;}
        const auto end=now();
        if (opt.overlay) hudFrame(end);
        submitted(start,before,end);
        ready=true;
    });
}
static void* __cdecl rasterFrame(void* rasterPtr,void* window,DWORD flags) {
    return submitRaster(rasterPtr,[&] {
        return reinterpret_cast<ShowRaster>(raster::target)(rasterPtr,window,flags);
    });
}
static bool useRaster() {
    if (!opt.overlay && !opt.stats && !opt.fps && !opt.engine()) return false;
    std::array<void*,119> methods{};
    if (!deviceCurrent() || !read(table,methods)) return false;
    for (unsigned i:{9u,18u,28u,34u,38u,41u,42u,57u,59u,65u,67u,83u,89u,92u,107u}) {
        MEMORY_BASIC_INFORMATION m{};
        if (!methods[i] || !VirtualQuery(methods[i],&m,sizeof m) || m.State!=MEM_COMMIT ||
            (m.Protect&PAGE_GUARD) || !(m.Protect&(PAGE_EXECUTE_READ|PAGE_EXECUTE_WRITECOPY|PAGE_EXECUTE_READWRITE))) {
            log("RenderWare: método D3D9 indisponível no slot %u.",i);
            return false;
        }
    }
    if (!engine::installRaster(reinterpret_cast<void*>(&rasterFrame))) {
        log("RenderWare: chamada de exibição não confirmada ou já modificada.");
        return false;
    }
    rasterMode=true;
    opt.cache=opt.batches=opt.instances=false;
    engine::prepare();
    enabled.store(true,std::memory_order_release);
    log("RenderWare ativo. D3D9 preservado. StateCache, SpriteBatch, Instancing e contagem DRAW inativos.");
    if (opt.overlay) log("Overlay oculto. Aguardando o registro do comando local.");
    return true;
}
static bool sameFile(const wchar_t* a,const wchar_t* b) {
    auto identity=[](const wchar_t* name,BY_HANDLE_FILE_INFORMATION& out){
        auto h=CreateFileW(name,0,FILE_SHARE_READ|FILE_SHARE_WRITE|FILE_SHARE_DELETE,
                           nullptr,OPEN_EXISTING,0,nullptr);
        if (h==INVALID_HANDLE_VALUE) return false;
        const auto ok=GetFileInformationByHandle(h,&out);
        return CloseHandle(h) && ok;
    };
    BY_HANDLE_FILE_INFORMATION x{},y{};
    return identity(a,x) && identity(b,y) && x.dwVolumeSerialNumber==y.dwVolumeSerialNumber &&
        x.nFileIndexLow==y.nFileIndexLow && x.nFileIndexHigh==y.nFileIndexHigh;
}
bool install() {
    if (!opt.engine() && !opt.overlay && !opt.stats && !opt.fps && !opt.cache) {log("D3D9 desligado no INI."); return false;}
    if (!initClock() || !hasReference(deviceSlot)) {log("QPC ou referência ao dispositivo ausente."); return false;}
    auto slot=reinterpret_cast<const void*>(deviceSlot);
    for (unsigned i=0;i<240 && !stop;++i) {
        Device* d=nullptr;
        if (read(slot,d) && d && read(d,table) && table) {
            Sleep(500);
            void** v=nullptr;
            if (read(slot,target) && d==target && read(d,v) && v==table) break;
        }
        target=nullptr; Sleep(250);
    }
    if (!target || stop) {log("Dispositivo indisponível."); return false;}
    wchar_t path[MAX_PATH]{},loaded[MAX_PATH]{};
    auto n=GetSystemDirectoryW(path,MAX_PATH);
    HMODULE sys=GetModuleHandleW(L"d3d9.dll");
    if (!sys || !n || n>MAX_PATH-12 || wcscat_s(path,L"\\d3d9.dll") ||
        !GetModuleFileNameW(sys,loaded,MAX_PATH) || !sameFile(path,loaded) ||
        !nativeTable(sys,path)) {
        log("Tabela D3D9 não confirmada. Verificando a apresentação pelo RenderWare.");
        if (useRaster()) return true;
        log("Sem apresentação compatível. Overlay e integração da engine inativos.");
        return false;
    }
    HMODULE keep{};
    if (!GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS|GET_MODULE_HANDLE_EX_FLAG_PIN,
        reinterpret_cast<LPCWSTR>(sys),&keep)) return false;
    for (auto b:bindings) {
        if (!wanted(b.slot)) continue;
        if (!replace(b.slot,original[b.slot],b.fn)) {
            log("Conflito no slot %u. Revertendo.",b.slot); removeHooks(); return false;
        }
        installed[b.slot]=b.fn;
    }
    if (!deviceCurrent()) {removeHooks(); return false;}
    engine::prepare();
    enabled.store(true,std::memory_order_release);
    if (opt.overlay) log("Overlay oculto. Aguardando o registro do comando local.");
    log("Present e Reset ativos. Filtro solicitado=%d. FPS=%u.",int(opt.cache),opt.fps);
    return true;
}
}
