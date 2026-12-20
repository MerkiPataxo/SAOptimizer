#include "temporary.hpp"
namespace sa::temporary {
static constexpr uintptr_t instance=0xC97B24;
static constexpr std::array<DWORD,4> expected{0x72F420,0x72F430,0x72F440,0x72F460};
static const std::array<DWORD,4> replacement{
    DWORD(&allocate),DWORD(&release),DWORD(&resize),DWORD(&zeroed)
};
static uintptr_t root{},address{};
static std::array<bool,4> applied{};

static bool unchangedCode() {
    wchar_t file[MAX_PATH]{};
    const auto n=GetModuleFileNameW(nullptr,file,MAX_PATH);
    if (!n || n>=MAX_PATH) return false;
    auto f=CreateFileW(file,GENERIC_READ,FILE_SHARE_READ|FILE_SHARE_DELETE,nullptr,OPEN_EXISTING,0,nullptr);
    if (f==INVALID_HANDLE_VALUE) return false;
    auto map=CreateFileMappingW(f,nullptr,PAGE_READONLY|SEC_IMAGE_NO_EXECUTE,0,0,nullptr);
    CloseHandle(f);
    if (!map) return false;
    auto view=static_cast<const BYTE*>(MapViewOfFile(map,FILE_MAP_READ,0,0,0));
    CloseHandle(map);
    if (!view) return false;
    bool ok=true;
    for (auto p:expected) {
        std::array<BYTE,12> disk{},liveCode{};
        auto entry=reinterpret_cast<const void*>(p);
        MEMORY_BASIC_INFORMATION m{};
        if (!VirtualQuery(entry,&m,sizeof m) || m.AllocationBase!=GetModuleHandleW(nullptr) ||
            !(m.Protect&(PAGE_EXECUTE_READ|PAGE_EXECUTE_WRITECOPY|PAGE_EXECUTE_READWRITE)) ||
            !read(view+(p-0x400000),disk) || !read(entry,liveCode) || disk!=liveCode ||
            disk[0]==0xEB || disk[0]==0xCC || disk[0]==0) {
            ok=false;break;
        }
        if (disk[0]==0xE9) {
            // A função de liberação do 1.0 US encaminha a chamada para o CRT do jogo.
            const auto dest=reinterpret_cast<const void*>(freeTarget);
            if (!originalFree(p,disk) || !VirtualQuery(dest,&m,sizeof m) ||
                m.AllocationBase!=GetModuleHandleW(nullptr) ||
                !(m.Protect&(PAGE_EXECUTE_READ|PAGE_EXECUTE_WRITECOPY|PAGE_EXECUTE_READWRITE)) ||
                !read(view+(freeTarget-0x400000),disk) || !read(dest,liveCode) ||
                disk!=liveCode || disk[0]!=0x6A || disk[1]!=0x0C) {
                ok=false;break;
            }
        }
    }
    UnmapViewOfFile(view);
    return ok;
}

static bool sameRoot() {
    uintptr_t current{};
    return root && read(reinterpret_cast<const void*>(instance),current) && current==root;
}
static bool exchangeSlot(unsigned i,DWORD before,DWORD after) {
    if (!sameRoot()) return false;
    auto ptr=reinterpret_cast<LONG*>(address+4*i);
    DWORD old=0,ignored=0;
    MEMORY_BASIC_INFORMATION m{};
    if (!VirtualQuery(ptr,&m,sizeof m) || m.State!=MEM_COMMIT || m.Protect!=PAGE_READWRITE ||
        !VirtualProtect(ptr,sizeof(LONG),PAGE_READWRITE,&old)) return false;
    const auto actual=InterlockedCompareExchange(ptr,LONG(after),LONG(before));
    if (!VirtualProtect(ptr,sizeof(LONG),old,&ignored)) log("Falha ao restaurar proteção do alocador.");
    return DWORD(actual)==before;
}
bool owned() {
    std::array<DWORD,4> current{};
    return sameRoot() && read(reinterpret_cast<const void*>(address),current) && current==replacement;
}
void stopPool() {
    active=false;
    if (!address) return;
    for (auto i:{0u,3u,2u,1u}) {
        if (applied[i] && !exchangeSlot(i,replacement[i],expected[i]))
            log("RenderWare alterado. Slot %u preservado.",i);
        applied[i]=false;
    }
    // Blocos em uso pertencem ao heap de origem. Só os livres são devolvidos aqui.
    if (sameRoot() && unchangedCode()) drain();
    else log("RenderWare encerrado ou alterado. Sem chamadas a callbacks desconhecidos.");
    address=0;
}
bool start() {
    if (!opt.allocator) return false;
    if (!hasReference(instance) || !unchangedCode()) {
        log("Allocator ignorado. Código original ou referência do RenderWare não confirmados.");
        return false;
    }
    for (unsigned i=0;i<100 && !stop;++i) {
        if (read(reinterpret_cast<const void*>(instance),root) && root>=0x10000 &&
            root<=0x7ffffc00 && !(root&3)) break;
        root=0; Sleep(100);
    }
    if (!root || stop) {log("Allocator sem instância ativa.");return false;}
    // RwMemoryFunctions começa em 0x134. A tabela de strings ocupa 0x108.
    constexpr size_t offset=0x134;
    address=root+offset;
    std::array<DWORD,4> verify{};
    if (!read(reinterpret_cast<const void*>(address),verify) || verify!=expected) {
        address=0;log("Allocator sem os quatro callbacks originais em RwGlobals.");return false;
    }
    Sleep(150);
    if (!sameRoot() || !read(reinterpret_cast<const void*>(address),verify) || verify!=expected || stop) {
        address=0;log("Instância RenderWare instável. Alocador preservado.");return false;
    }
    original={reinterpret_cast<Alloc>(expected[0]),reinterpret_cast<Free>(expected[1]),
              reinterpret_cast<Resize>(expected[2]),reinterpret_cast<Zero>(expected[3])};
    for (auto i:{1u,2u,3u,0u}) {
        if (!exchangeSlot(i,expected[i],replacement[i])) {
            log("Conflito no alocador. Revertendo.");stopPool();return false;
        }
        applied[i]=true;
    }
    if (!owned()) { stopPool();return false; }
    active=true;
    log("Allocator ativo. Cache de blocos temporários RenderWare até 4096 bytes.");
    return true;
}
}
