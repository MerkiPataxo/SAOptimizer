#include "hud.hpp"
#include "commands.hpp"
namespace sa {
namespace {
using namespace commands;
using Add=void (__thiscall*)(Input*,const char*,Callback);
struct Layout {DWORD input,add;};
static Layout layout{};
static HMODULE client{};
static std::atomic<Status> registration{waiting};
static std::atomic<ULONGLONG> nextPoll{};
static std::atomic_bool received{},shortcut{},rendering{};
static void __cdecl toggle(const char* args) {
    if (enabled.load() && !stop.load()) {
        received=true;
        hud::requested.store(hud::command(hud::requested.load(),args?args:""));
        hudIdle.store(false);
    }
}

static bool knownCode(HMODULE module,DWORD offset) {
    wchar_t path[MAX_PATH]{};
    auto n=GetModuleFileNameW(module,path,MAX_PATH);
    if (!n || n>=MAX_PATH) return false;
    auto f=CreateFileW(path,GENERIC_READ,FILE_SHARE_READ|FILE_SHARE_DELETE,nullptr,OPEN_EXISTING,0,nullptr);
    if (f==INVALID_HANDLE_VALUE) return false;
    auto map=CreateFileMappingW(f,nullptr,PAGE_READONLY|SEC_IMAGE_NO_EXECUTE,0,0,nullptr);
    CloseHandle(f);
    if (!map) return false;
    auto data=static_cast<const BYTE*>(MapViewOfFile(map,FILE_MAP_READ,0,0,0));
    CloseHandle(map);
    if (!data) return false;
    const auto entry=reinterpret_cast<const BYTE*>(module)+offset;
    MEMORY_BASIC_INFORMATION m{};
    std::array<BYTE,8> mem{},file{};
    const bool ok=VirtualQuery(entry,&m,sizeof m) && m.AllocationBase==module &&
        (m.Protect&(PAGE_EXECUTE_READ|PAGE_EXECUTE_WRITECOPY|PAGE_EXECUTE_READWRITE)) &&
        read(entry,mem) && read(data+offset,file) && mem==file && mem[0]!=0xe9 &&
        mem[0]!=0xeb && mem[0]!=0xcc && mem[0]!=0;
    UnmapViewOfFile(data);
    return ok;
}
}
// No caminho ocioso, só acordar o painel para verificar o atalho e a lista.
bool canSkipOverlayPoll() noexcept {return GetTickCount64()<nextPoll.load(std::memory_order_relaxed);}
bool prepareCommand(const char* version,HMODULE module) {
    if (!version || !module) return false;
    if (!std::strcmp(version,"0.3.7-R1")) layout={0x21A0E8,0x65AD0};
    else if (!std::strcmp(version,"0.3.7-R3-1")) layout={0x26E8CC,0x69000};
    else if (!std::strcmp(version,"0.3.DL-R1")) layout={0x2ACA14,0x691B0};
    else return false;
    client=module;
    return knownCode(module,layout.add);
}
void registerCommand(IDirect3DDevice9* device) noexcept {
    const auto tick=GetTickCount64();
    if (tick<nextPoll.load(std::memory_order_relaxed)) return;
    nextPoll.store(tick+25,std::memory_order_relaxed);
    // A apresentação já confirmou o foco do jogo. Não registrar atalhos globais.
    static bool held{};
    const bool down=(GetAsyncKeyState(VK_F11)&0x8000)!=0;
    if (down && !held && (GetAsyncKeyState(VK_CONTROL)&0x8000)) {
        hud::requested.store(hud::cycle(hud::requested.load(),opt.profiler));
        hudIdle=false;
        shortcut=true;
    }
    held=down;
    static ULONGLONG retry{};
    if (tick<retry) return;
    retry=tick+1000;
    rendering=true;
    if (!client || GetModuleHandleW(L"samp.dll")!=client) {registration=unavailable;return;}
    auto base=reinterpret_cast<BYTE*>(client);
    Input* input{};
    Input copy{};
    if (!read(base+layout.input,input) || !input || !read(input,copy) ||
        (!rasterMode && copy.device!=device)) {registration=waiting;return;}
    const auto choice=commands::select(copy,toggle);
    if (choice!=addFps && choice!=addAlias) {registration=choice;return;}
    // A lista pode ser recriada em uma reconexão. Só registrar em código intacto.
    Input* current{};
    if (!knownCode(client,layout.add)) {registration=unavailable;retry=tick+10000;return;}
    if (!read(base+layout.input,current) || current!=input || !read(input,copy) ||
        (!rasterMode && copy.device!=device) || commands::select(copy,toggle)!=choice) {registration=waiting;return;}
    auto add=reinterpret_cast<Add>(base+layout.add);
    add(input,choice==addAlias?"saofps":"fps",toggle);
    const auto expected=choice==addAlias?alias:fps;
    registration=read(input,copy) && commands::select(copy,toggle)==expected ? expected : rejected;
}
void commandReport() noexcept {
    static int last=-1;
    if (received.exchange(false)) log("Overlay: comando local recebido.");
    if (shortcut.exchange(false)) log("Overlay: Ctrl+F11 recebido.");
    const int state=rendering.load()?int(registration.load()):-2;
    if (last==state) return;
    last=state;
    switch (state) {
    case -2: log("Overlay: aguardando quadro em primeiro plano.");break;
    case waiting: log("Overlay: aguardando o chat do SA-MP. Atalho Ctrl+F11 disponível.");break;
    case fps: case alias: log("Overlay registrado: /%s | Ctrl+F11",state==fps?"fps":"saofps");break;
    case occupied: log("Overlay: /fps e /saofps ocupados. Use Ctrl+F11.");break;
    case full: log("Overlay: lista de comandos cheia. Use Ctrl+F11.");break;
    case invalid: log("Overlay: lista de comandos inválida. Use Ctrl+F11.");break;
    case unavailable: log("Overlay: registro do cliente indisponível. Use Ctrl+F11.");break;
    case rejected: log("Overlay: registro não confirmado. Use Ctrl+F11.");break;
    }
}
}
