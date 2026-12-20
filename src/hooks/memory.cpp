#include "plugin.hpp"
namespace sa {
void memoryReport() {
    if (opt.adaptive && opt.log) {
        uintptr_t at=0;
        SIZE_T largest=0;
        unsigned regions=0;
        MEMORY_BASIC_INFORMATION m{};
        while (VirtualQuery(reinterpret_cast<void*>(at),&m,sizeof m)) {
            if (m.State==MEM_FREE) {largest=std::max(largest,m.RegionSize);++regions;}
            const auto next=uintptr_t(m.BaseAddress)+m.RegionSize;
            if(next<=at) break;
            at=next;
        }
        log("Espaço virtual: regioes_livres=%u maior_MiB=%u",regions,unsigned(largest>>20));
    }
    MEMORYSTATUSEX info{};
    info.dwLength=sizeof(info);
    if (GlobalMemoryStatusEx(&info))
        log("Espaço virtual livre=%llu MiB. Heap, pools e LAA preservados.",info.ullAvailVirtual>>20);
    else log("GlobalMemoryStatusEx falhou: %lu",GetLastError());
}

void schedule(bool on) {
    static DWORD previous=0;
    static DWORD_PTR mask=0;
    const HANDLE p=GetCurrentProcess();
    const DWORD current=GetPriorityClass(p);
    if (on && opt.priority) {
        if (current==NORMAL_PRIORITY_CLASS && SetPriorityClass(p,ABOVE_NORMAL_PRIORITY_CLASS)) {
            previous=current;
            log("Prioridade do processo acima do normal.");
        } else log("Prioridade preservada. Valor anterior não padrão ou acesso negado.");
    } else if (!on && previous) {
        if (current==ABOVE_NORMAL_PRIORITY_CLASS && !SetPriorityClass(p,previous))
            log("Falha ao restaurar prioridade: %lu",GetLastError());
        previous=0;
    }
    if ((on && !opt.affinity) || (!on && !mask)) return;
    DWORD_PTR active=0,system=0;
    if (!GetProcessAffinityMask(p,&active,&system)) { log("Afinidade indisponível."); return; }
    if (on) {
        if ((active&opt.affinity)==opt.affinity && active!=opt.affinity &&
            SetProcessAffinityMask(p,opt.affinity)) {
            mask=active; log("Afinidade aplicada: 0x%lX",opt.affinity);
        } else log("Afinidade preservada. Máscara igual, incompatível ou sem permissão.");
    } else {
        if (active==opt.affinity && !SetProcessAffinityMask(p,mask))
            log("Falha ao restaurar afinidade: %lu",GetLastError());
        mask=0;
    }
}
}
