#include "hud.hpp"
namespace sa {
namespace {
using Callback=void (__cdecl*)(const char*);
struct Input {
    IDirect3DDevice9* device;
    void* dialog;
    void* edit;
    Callback handlers[144];
    char names[144][33];
    int count;
};
static_assert(offsetof(Input,count)==0x14dc);
using Add=void (__thiscall*)(Input*,const char*,Callback);
struct Layout {DWORD input,add;};
static Layout layout{};
static HMODULE client{};
static std::atomic<int> registration{};
static void __cdecl toggle(const char* args) {
    if (enabled.load() && !stop.load()) {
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
bool commandReady() noexcept {return registration.load()!=0;}
bool prepareCommand(const char* version,HMODULE module) {
    if (!version || !module) return false;
    if (!std::strcmp(version,"0.3.7-R1")) layout={0x21A0E8,0x65AD0};
    else if (!std::strcmp(version,"0.3.7-R3-1")) layout={0x26E8CC,0x69000};
    else if (!std::strcmp(version,"0.3.DL-R1")) layout={0x2ACA14,0x691B0};
    else return false;
    client=module;
    return knownCode(client,layout.add);
}
void registerCommand(IDirect3DDevice9* device) noexcept {
    if (registration.load()!=0) return;
    static ULONGLONG retry{};
    const auto tick=GetTickCount64();
    if (tick<retry) return;
    retry=tick+1000;
    if (!client || GetModuleHandleW(L"samp.dll")!=client) {registration=-1;return;}
    auto base=reinterpret_cast<BYTE*>(client);
    Input* input{};
    Input copy{};
    if (!read(base+layout.input,input) || !input || !read(input,copy) ||
        !copy.edit || !copy.dialog || !copy.count || !copy.device || (!rasterMode && copy.device!=device)) return;
    if (copy.count<0 || copy.count>=143) {registration=-1;return;}
    bool fps=false,alt=false;
    for(int i=0;i<copy.count;++i) {
        fps|=_strnicmp(copy.names[i],"fps",33)==0;
        alt|=_strnicmp(copy.names[i],"saofps",33)==0;
    }
    if (fps && alt) {registration=-1;return;}
    auto add=reinterpret_cast<Add>(base+layout.add);
    add(input,fps?"saofps":"fps",toggle);
    Callback result{};
    registration=read(&input->handlers[copy.count],result) && result==toggle ? (fps?2:1) : -1;
}
void commandReport() noexcept {
    static int last=0;
    int state=registration.load();
    if (last==state) return;
    last=state;
    if (state<0) log("Overlay indisponível. Verifique os comandos locais e o cliente.");
    else log("Overlay registrado: /%s",state==1?"fps":"saofps");
}
}
