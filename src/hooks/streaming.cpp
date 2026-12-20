#include "plugin.hpp"
namespace sa {
static bool available=false;
void streamingInit() {
    available=opt.streaming && hasReference(usedSlot) && hasReference(queueSlot);
    log("Leitura de streaming: %s",available ? "ativa" : "inativa por configuração ou referência ausente");
}
void streamingReport() {
    if (!available) return;
    DWORD bytes=0;
    int requests=0;
    if (!read(reinterpret_cast<const void*>(usedSlot),bytes) ||
        !read(reinterpret_cast<const void*>(queueSlot),requests) ||
        requests<0 || requests>1000000) {
        available=false;
        log("Contadores de streaming inconsistentes. Monitor desativado."); return;
    }
    log("t=%llu streaming_KiB=%lu pedidos=%d",GetTickCount64(),bytes/1024,requests);
}
}
