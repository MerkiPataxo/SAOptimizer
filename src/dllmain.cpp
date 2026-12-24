#include "plugin.hpp"
#include "hooks/engine.hpp"
#include <process.h>
#include <exception>

static_assert(sizeof(void*)==4);
namespace sa {
static unsigned __stdcall service(void* module) noexcept {
    bool scheduled=false,hooks=false;
    try {
        if (!configure(static_cast<HMODULE>(module))) return 1;
        log("\nSAOptimizer 0.6.0 | pid=%lu modo_seguro=%d",GetCurrentProcessId(),int(opt.safe));
        if (!detect()) { log("Desativado. Nenhum hook instalado."); return 0; }
        memoryReport();
        if (opt.safe) {log("Modo seguro. Nenhum hook ou ajuste aplicado."); return 0;}
        const auto flag=folder+L"SAOptimizer.stop";
        if (GetFileAttributesW(flag.c_str())!=INVALID_FILE_ATTRIBUTES) {
            log("SAOptimizer.stop presente. Nenhum ajuste."); return 0;
        }
        streamingInit();
        hooks=install();
        const bool jobs=startEngineJobs();
        if (!jobs && !hooks && !opt.priority && !opt.affinity && !opt.streaming) return 0;
        unsigned cycles=0;
        while (!stop.load()) {
            if (GetFileAttributesW(flag.c_str())!=INVALID_FILE_ATTRIBUTES) break;
            const bool focus=foreground();
            if (focus!=scheduled) {schedule(focus); scheduled=focus;}
            if (hooks && opt.overlay) hudSample();
            if (hooks && (opt.stats || opt.overlay || opt.benchmark)) flush(false);
            if ((++cycles%5)==0) {
                if (hooks && !opt.stats && !opt.overlay && !opt.benchmark) flush(false);
                streamingReport();
                if (hooks && opt.engine()) engine::report();
                if (jobs) reportEngineJobs();
                if (opt.streaming) memoryReport();
                if (hooks) {
                    // A troca completa do dispositivo exige nova validação em outra sessão.
                    if (!deviceCurrent()) {log("Dispositivo substituído. Encerrando."); break;}
                }
            }
            Sleep(1000);
        }
    } catch (...) { log("Falha de inicialização ou serviço. Revertendo."); }
    engine::finish();
    hudClose();
    stopEngineJobs();
    removeHooks();
    if (scheduled) schedule(false);
    flush(true);
    log("Serviço encerrado. Para reativar, reinicie o jogo.");
    return 0;
}
}
extern "C" __declspec(dllexport) void __cdecl SAOptimizerStop() noexcept {
    sa::stop.store(true);
}
BOOL WINAPI DllMain(HINSTANCE instance,DWORD reason,LPVOID) {
    if (reason==DLL_PROCESS_ATTACH) {
        HMODULE pin{};
        if (!GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS|GET_MODULE_HANDLE_EX_FLAG_PIN,
            reinterpret_cast<LPCWSTR>(instance),&pin)) return FALSE;
        const auto thread=_beginthreadex(nullptr,0,sa::service,instance,0,nullptr);
        if (!thread) {OutputDebugStringW(L"SAOptimizer: falha ao criar a thread."); return FALSE;}
        CloseHandle(reinterpret_cast<HANDLE>(thread));
    }
    return TRUE;
}
