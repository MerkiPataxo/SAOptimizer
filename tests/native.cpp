#include "plugin.hpp"
#include <cstdio>
#include "hooks/hud.hpp"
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
int main() {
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
