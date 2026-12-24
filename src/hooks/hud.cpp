#include "hud.hpp"
#include <psapi.h>
#include <pdh.h>
#include <pdhmsg.h>
#include <cwchar>
#include <memory>
#include <new>

namespace sa {
namespace {
using namespace hud;
static SRWLOCK infoLock=SRWLOCK_INIT;
static Info shared{};
static Mode current{};
static Meter meter{};
static Batch batch{};
static int64_t frequency{};
static bool dirty=true;
enum class Draw { idle, buffer, target, viewport, scene, shown, failed };
static std::atomic<Draw> result{Draw::idle};
struct Usage {
    PDH_HQUERY query{};
    PDH_HCOUNTER counter{};
    bool started{};
    uint64_t wall{},cpu{};
    DWORD cores{};
    std::unique_ptr<BYTE[]> buffer;
    DWORD capacity{};
    void close() {
        if(query) PdhCloseQuery(query);
        query=nullptr;counter=nullptr;started=false;wall=cpu=capacity=0;
        buffer.reset();
    }
    static uint64_t ticks(FILETIME v) {
        return (uint64_t(v.dwHighDateTime)<<32)|v.dwLowDateTime;
    }
    int gpu() {
        if(!started) {
            started=true;
            if (PdhOpenQueryW(nullptr,0,&query)==ERROR_SUCCESS &&
                PdhAddEnglishCounterW(query,L"\\GPU Engine(*)\\Utilization Percentage",0,&counter)==ERROR_SUCCESS)
                PdhCollectQueryData(query);
            return -1;
        }
        if (!counter || PdhCollectQueryData(query)!=ERROR_SUCCESS) return -1;
        DWORD size=0,count=0;
        if (PdhGetFormattedCounterArrayW(counter,PDH_FMT_DOUBLE,&size,&count,nullptr)!=PDH_MORE_DATA ||
            !size || size>4*1024*1024) return -1;
        if (size>capacity) {
            auto b=std::unique_ptr<BYTE[]>(new(std::nothrow) BYTE[size]);
            if (!b) return -1;
            buffer=std::move(b);capacity=size;
        }
        auto data=reinterpret_cast<PDH_FMT_COUNTERVALUE_ITEM_W*>(buffer.get());
        size=capacity;
        if (PdhGetFormattedCounterArrayW(counter,PDH_FMT_DOUBLE,&size,&count,data)!=ERROR_SUCCESS) return -1;
        wchar_t prefix[32]{};
        swprintf_s(prefix,L"pid_%lu_",GetCurrentProcessId());
        int result=-1;
        for(DWORD i=0;i<count;++i) {
            auto name=data[i].szName;
            const auto& value=data[i].FmtValue;
            if (name && !wcsncmp(name,prefix,wcslen(prefix)) && wcsstr(name,L"engtype_3D") &&
                (value.CStatus==PDH_CSTATUS_VALID_DATA || value.CStatus==PDH_CSTATUS_NEW_DATA) &&
                value.doubleValue>=0 && value.doubleValue<=100)
                result=std::max(result,int(value.doubleValue+.5));
        }
        return result;
    }
    Info sample() {
        Info info{};
        info.activity=engineActivity();
        PROCESS_MEMORY_COUNTERS mem{};
        if (GetProcessMemoryInfo(GetCurrentProcess(),&mem,sizeof mem)) info.ram=int(mem.WorkingSetSize>>20);
        FILETIME a{},b{},k{},u{};
        if (GetProcessTimes(GetCurrentProcess(),&a,&b,&k,&u)) {
            const auto t=GetTickCount64(),v=ticks(k)+ticks(u);
            if (!cores) {SYSTEM_INFO sys{};GetSystemInfo(&sys);cores=sys.dwNumberOfProcessors;}
            if (wall && t>wall && v>=cpu && cores)
                info.cpu=std::min(100,int(.5+double(v-cpu)/(100.*double(t-wall)*cores)));
            wall=t;cpu=v;
        }
        info.gpu=gpu();
        return info;
    }
};
static Usage usage;

static IDirect3DSurface9* pixels{};
static bool refresh=true,plainFallback=false;
static void releasePixels() {
    if (pixels) pixels->Release();
    pixels=nullptr;refresh=true;
}
static bool copyCounter(IDirect3DDevice9* d,IDirect3DSurface9* back) {
    if (!pixels) {
        D3DSURFACE_DESC desc{};
        if (FAILED(back->GetDesc(&desc)) || desc.MultiSampleType!=D3DMULTISAMPLE_NONE ||
            (desc.Format!=D3DFMT_X8R8G8B8 && desc.Format!=D3DFMT_A8R8G8B8) ||
            desc.Width<122 || desc.Height<36 ||
            FAILED(d->CreateOffscreenPlainSurface(112,26,desc.Format,D3DPOOL_SYSTEMMEM,&pixels,nullptr))) return false;
    }
    if (refresh) {
        D3DLOCKED_RECT locked{};
        if (FAILED(pixels->LockRect(&locked,nullptr,0))) return false;
        const bool ok=batch.raster(static_cast<DWORD*>(locked.pBits),locked.Pitch/4,112,26);
        if (FAILED(pixels->UnlockRect()) || !ok) return false;
        refresh=false;
    }
    const POINT corner{10,10};
    return SUCCEEDED(d->UpdateSurface(pixels,nullptr,back,&corner));
}
static Draw draw(IDirect3DDevice9* d) noexcept {
    IDirect3DSurface9 *back=nullptr,*rt=nullptr;
    if (FAILED(d->GetBackBuffer(0,0,D3DBACKBUFFER_TYPE_MONO,&back)) || !back) return Draw::buffer;
    // UpdateSurface usa o próprio back buffer mesmo quando o wrapper expõe outro alvo.
    if (current==Mode::fps && !plainFallback) {
        if (copyCounter(d,back)) {back->Release();return Draw::shown;}
        plainFallback=true;
        releasePixels();
    }
    const bool ok=SUCCEEDED(d->GetRenderTarget(0,&rt)) && rt==back;
    back->Release();
    if (rt) rt->Release();
    if (!ok) return Draw::target;
    D3DVIEWPORT9 view{};
    if (FAILED(d->GetViewport(&view)) || view.X || view.Y || view.Width<124 || view.Height<40) return Draw::viewport;
    IDirect3DStateBlock9* state=nullptr;
    if (FAILED(d->CreateStateBlock(D3DSBT_ALL,&state)) || !state) return Draw::failed;
    if (FAILED(d->BeginScene())) {state->Release();return Draw::scene;}
    bool rendered=SUCCEEDED(d->SetPixelShader(nullptr)) && SUCCEEDED(d->SetVertexShader(nullptr)) &&
        SUCCEEDED(d->SetFVF(D3DFVF_XYZRHW|D3DFVF_DIFFUSE)) &&
        SUCCEEDED(d->SetTexture(0,nullptr)) &&
        SUCCEEDED(d->SetTextureStageState(0,D3DTSS_COLOROP,D3DTOP_SELECTARG1)) &&
        SUCCEEDED(d->SetTextureStageState(0,D3DTSS_COLORARG1,D3DTA_DIFFUSE)) &&
        SUCCEEDED(d->SetTextureStageState(0,D3DTSS_ALPHAOP,D3DTOP_SELECTARG1)) &&
        SUCCEEDED(d->SetTextureStageState(0,D3DTSS_ALPHAARG1,D3DTA_DIFFUSE)) &&
        SUCCEEDED(d->SetTextureStageState(1,D3DTSS_COLOROP,D3DTOP_DISABLE));
    struct Setting { D3DRENDERSTATETYPE key;DWORD value; };
    constexpr Setting settings[]={{D3DRS_ZENABLE,0},{D3DRS_ZWRITEENABLE,0},{D3DRS_ALPHATESTENABLE,0},
        {D3DRS_ALPHABLENDENABLE,0},{D3DRS_FOGENABLE,0},{D3DRS_STENCILENABLE,0},
        {D3DRS_SCISSORTESTENABLE,0},{D3DRS_CULLMODE,D3DCULL_NONE},{D3DRS_LIGHTING,0},
        {D3DRS_FILLMODE,D3DFILL_SOLID},{D3DRS_COLORWRITEENABLE,7},{D3DRS_SRGBWRITEENABLE,0}};
    for(auto s:settings) rendered=rendered && SUCCEEDED(d->SetRenderState(s.key,s.value));
    if (rendered) rendered=SUCCEEDED(d->DrawPrimitiveUP(D3DPT_TRIANGLELIST,batch.count/3,
                                                       batch.vertices.data(),sizeof(Vertex)));
    const auto end=d->EndScene();
    const auto restored=state->Apply();
    state->Release();
    return rendered && SUCCEEDED(end) && SUCCEEDED(restored) ? Draw::shown : Draw::failed;
}
}
void hudSample() noexcept {
    commandReport();
    static Draw last=Draw::idle;
    auto status=result.load();
    if (last!=status) {
        last=status;
        switch (status) {
        case Draw::idle: log("Overlay oculto."); break;
        case Draw::buffer: log("Overlay: back buffer indisponível."); break;
        case Draw::target: log("Overlay: alvo atual diferente do back buffer."); break;
        case Draw::viewport: log("Overlay: área de desenho incompatível."); break;
        case Draw::scene: log("Overlay: BeginScene indisponível."); break;
        case Draw::shown: log("Overlay: desenho enviado ao dispositivo."); break;
        case Draw::failed: log("Falha ao desenhar o overlay. Contador oculto."); break;
        }
    }
    if (hud::requested!=hud::Mode::details || !foreground()) {
        if (usage.started) usage.close();
        return;
    }
    auto snapshot=usage.sample();
    AcquireSRWLockExclusive(&infoLock);
    shared=snapshot;
    ReleaseSRWLockExclusive(&infoLock);
}
void hudClose() noexcept {
    hud::requested=hud::Mode::hidden;
    usage.close();
}
void hudInvalidate() noexcept {
    releasePixels();
    plainFallback=false;
    meter.previous=meter.start=0;
    meter.frames=meter.fps=meter.n=0;
    meter.mean=meter.low=0;
    dirty=true;
}
void hudDraw(IDirect3DDevice9* device) noexcept {
    const auto mode=hud::requested.load();
    if (current!=mode) {current=mode;hudInvalidate();if (mode==hud::Mode::hidden) result=Draw::idle;}
    if (current==hud::Mode::hidden) {
        hudIdle.store(true);
        if (hud::requested.load()!=hud::Mode::hidden) hudIdle.store(false);
        return;
    }
    if (!frequency) {
        LARGE_INTEGER freq{};
        if (!QueryPerformanceFrequency(&freq)) return;
        frequency=freq.QuadPart;
    }
    if (dirty) {
        static hud::Info copy{};
        if (current==hud::Mode::details && TryAcquireSRWLockShared(&infoLock)) {
            copy=shared;
            ReleaseSRWLockShared(&infoLock);
        }
        if (current>=hud::Mode::bench) batch.diagnostics(current);
        else if (current==hud::Mode::profiler || current==hud::Mode::motor) {
            engine::Profile report{};
            bool ready=engine::snapshot(report);
            if (current==hud::Mode::motor) batch.motor(report,ready);
            else batch.profile(report,ready);
        } else batch.build(meter,copy,current==hud::Mode::details);
        refresh=true;
        dirty=false;
    }
    const auto status=draw(device);
    if (result.load()!=status) result=status;
    if (status==Draw::failed) {
        hud::requested=hud::Mode::hidden;
        current=hud::Mode::hidden;
        hudInvalidate();
    }
}
void hudFrame(int64_t ticks) noexcept {
    if (current!=hud::Mode::hidden && frequency && meter.add(ticks,frequency,current==hud::Mode::details))
        dirty=true;
}
}
