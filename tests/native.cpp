#include "plugin.hpp"
#include <cstdio>
#include "hooks/hud.hpp"
#include "hooks/objects.hpp"
#include "objects.inl"
#include <cstdarg>

// Este executável cria seu próprio dispositivo. Não carrega o jogo nem o cliente.
namespace sa {
static IDirect3DDevice9* testDevice{};
Activity engineActivity() noexcept {return {};}
namespace engine {void note(unsigned,spatial::Point,float) {}}
bool hasReference(DWORD slot) {return slot==uintptr_t(&testDevice);}
void log(const char* format,...) noexcept {
    va_list args;
    va_start(args,format);
    vprintf(format,args);
    va_end(args);
    puts("");
}
bool inTestWindow() noexcept { return true; }
}
#define deviceSlot uintptr_t(&testDevice)
#define foreground inTestWindow
#include "../src/hooks/d3d9.cpp"
#undef foreground
#undef deviceSlot
static HRESULT WINAPI rejectBlock(IDirect3DDevice9*) {return D3DERR_INVALIDCALL;}
static bool verifyPanel(IDirect3DDevice9* d,sa::hud::Mode mode) {
    using namespace sa;
    if (FAILED(d->Clear(0,nullptr,D3DCLEAR_TARGET,0,1,0))) return false;
    hud::requested=mode;
    unsigned sent=0;
    if (submitRaster(d,[&]() -> void* {++sent;return d;})!=d || sent!=1 || !owner) return false;
    hudSample();
    IDirect3DSurface9 *back{},*copy{};
    D3DSURFACE_DESC desc{};
    D3DLOCKED_RECT data{};
    int green=0;
    if (SUCCEEDED(d->GetBackBuffer(0,0,D3DBACKBUFFER_TYPE_MONO,&back)) &&
        SUCCEEDED(back->GetDesc(&desc)) && desc.Width>=122 && desc.Height>=36 &&
        SUCCEEDED(d->CreateOffscreenPlainSurface(desc.Width,desc.Height,desc.Format,D3DPOOL_SYSTEMMEM,&copy,nullptr)) &&
        SUCCEEDED(d->GetRenderTargetData(back,copy)) &&
        SUCCEEDED(copy->LockRect(&data,nullptr,D3DLOCK_READONLY))) {
        for (unsigned y=10;y<36;++y) {
            auto row=reinterpret_cast<const DWORD*>(static_cast<const BYTE*>(data.pBits)+y*data.Pitch);
            for (unsigned x=10;x<122;++x) green+=((row[x]&0xffffff)==0x86ffbd);
        }
        copy->UnlockRect();
    }
    if (copy) copy->Release();
    if (back) back->Release();
    printf("Painel %d: %d pixels de texto na primeira linha.\n",int(mode),green);
    return green>=20;
}
int main(int argc,char** argv) {
    using namespace sa;
    HWND w=CreateWindowExW(0,L"STATIC",L"SAOptimizer test",WS_POPUP,0,0,64,64,
                           nullptr,nullptr,GetModuleHandleW(nullptr),nullptr);
    if (!w) return 10;
    auto api=Direct3DCreate9(D3D_SDK_VERSION);
    if (!api) return 11;
    D3DPRESENT_PARAMETERS p{};
    p.Windowed=TRUE;
    p.SwapEffect=D3DSWAPEFFECT_DISCARD;
    p.BackBufferWidth=640; p.BackBufferHeight=480;
    p.hDeviceWindow=w;
    p.PresentationInterval=D3DPRESENT_INTERVAL_IMMEDIATE;
    HRESULT hr=D3DERR_NOTAVAILABLE;
    for (UINT i=0;i<api->GetAdapterCount() && !testDevice;++i) {
        D3DADAPTER_IDENTIFIER9 info{};
        api->GetAdapterIdentifier(i,0,&info);
        D3DDISPLAYMODE mode{};
        api->GetAdapterDisplayMode(i,&mode);
        D3DCAPS9 caps{};
        auto c=api->GetDeviceCaps(i,D3DDEVTYPE_HAL,&caps);
        printf("Adapter %u %s %u x %u format=%u caps=%08lx\n",i,info.Description,
               mode.Width,mode.Height,unsigned(mode.Format),c);
        for (auto flags:{D3DCREATE_HARDWARE_VERTEXPROCESSING,D3DCREATE_SOFTWARE_VERTEXPROCESSING}) {
            auto params=p;
            params.BackBufferFormat=D3DFMT_X8R8G8B8;
            hr=api->CreateDevice(i,D3DDEVTYPE_HAL,w,flags,&params,&testDevice);
            printf("CreateDevice flags=%lx hr=%08lx\n",DWORD(flags),hr);
            if (SUCCEEDED(hr)) {p=params;break;}
        }
    }
    if (FAILED(hr)) {
        puts("HAL indisponivel. Tentando dispositivo sem renderizacao (NULLREF).");
        hr=api->CreateDevice(0,D3DDEVTYPE_NULLREF,w,D3DCREATE_SOFTWARE_VERTEXPROCESSING,&p,&testDevice);
        if (FAILED(hr)) {printf("NULLREF %08lx\n",hr);return 12;}
    }
    auto d=testDevice;
    if (argc==2 && std::strcmp(argv[1],"--hud")==0) {
        target=d;
        if (!initClock() || !read(d,table)) return 25;
        rasterMode=true;
        opt.overlay=true;
        enabled=true;
        original[60]=reinterpret_cast<void*>(&rejectBlock);
        recording=false;
        if (sa::begin(d)!=D3DERR_INVALIDCALL || recording || blockActive) return 26;
        for (auto mode:{hud::Mode::fps,hud::Mode::details,hud::Mode::profiler,hud::Mode::motor,
                       hud::Mode::status,hud::Mode::diagnostic,hud::Mode::costs,hud::Mode::bench})
            if (!verifyPanel(d,mode)) return 24;
        hudClose();hudInvalidate();
        if (!compareObjects(d)) return 27;
        d->Release();api->Release();DestroyWindow(w);
        return 0;
    }
    opt.stats=true; opt.cache=true; opt.fps=60; opt.timer=true;
    if (!install()) return 13;
    for (int i=0;i<10;++i) {
        if (FAILED(d->Clear(0,nullptr,D3DCLEAR_TARGET,0,1,0))) return 14;
        if (FAILED(d->Present(nullptr,nullptr,nullptr,nullptr))) return 15;
    }
    if (FAILED(d->SetRenderState(D3DRS_LIGHTING,FALSE)) ||
        FAILED(d->SetRenderState(D3DRS_LIGHTING,FALSE)) || !skipped.load()) return 16;
    auto prior=skipped.load();
    IDirect3DStateBlock9* block=nullptr;
    if (FAILED(d->BeginStateBlock()) ||
        FAILED(d->SetRenderState(D3DRS_LIGHTING,FALSE)) ||
        FAILED(d->SetRenderState(D3DRS_LIGHTING,FALSE)) ||
        FAILED(d->EndStateBlock(&block)) || !block || skipped!=prior) return 17;
    if (FAILED(d->SetRenderState(D3DRS_LIGHTING,TRUE)) || FAILED(block->Apply())) return 18;
    block->Release();
    DWORD actual=1;
    if (FAILED(d->GetRenderState(D3DRS_LIGHTING,&actual)) || actual) return 19;
    hud::requested=hud::Mode::fps;
    hudDraw(d);
    if (hud::requested!=hud::Mode::fps || FAILED(d->GetRenderState(D3DRS_LIGHTING,&actual)) || actual) return 22;
    hud::requested=hud::Mode::details;
    hudDraw(d);
    if (hud::requested!=hud::Mode::details) return 23;
    hudClose();
    if (FAILED(d->Reset(&p)) || resets!=1) return 20;
    removeHooks();
    for (const auto b:bindings) if (table[b.slot]!=original[b.slot]) return 21;
    flush(true);
    d->Release();
    api->Release();
    DestroyWindow(w);
    puts("D3D9 OK");
    return 0;
}
