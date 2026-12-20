#include "plugin.hpp"
#include <vector>
namespace sa {
static bool headers(HMODULE module,IMAGE_NT_HEADERS32& nt) {
    IMAGE_DOS_HEADER dos{};
    if (!module || !read(module,dos) || dos.e_magic!=IMAGE_DOS_SIGNATURE ||
        dos.e_lfanew<64 || dos.e_lfanew>0x10000) return false;
    return read(reinterpret_cast<const BYTE*>(module)+dos.e_lfanew,nt) &&
        nt.Signature==IMAGE_NT_SIGNATURE && nt.FileHeader.Machine==IMAGE_FILE_MACHINE_I386 &&
        nt.OptionalHeader.Magic==IMAGE_NT_OPTIONAL_HDR32_MAGIC &&
        nt.FileHeader.SizeOfOptionalHeader==sizeof(IMAGE_OPTIONAL_HEADER32);
}
bool detect() {
    HMODULE game=GetModuleHandleW(nullptr);
    IMAGE_NT_HEADERS32 nt{};
    wchar_t name[1024]{};
    WIN32_FILE_ATTRIBUTE_DATA a{};
    const auto n=GetModuleFileNameW(game,name,1024);
    if (!n || n>=1024 || !GetFileAttributesExW(name,GetFileExInfoStandard,&a) || !headers(game,nt)) {
        log("Não foi possível ler o executável."); return false;
    }
    const auto entry=nt.OptionalHeader.AddressOfEntryPoint;
    const DWORD stamp=nt.FileHeader.TimeDateStamp, image=nt.OptionalHeader.SizeOfImage;
    log("GTA tamanho=%lu entrada=%08lX dataPE=%08lX imagem=%08lX LAA=%d",
        a.nFileSizeLow,entry,stamp,image,!!(nt.FileHeader.Characteristics & IMAGE_FILE_LARGE_ADDRESS_AWARE));
    if (a.nFileSizeHigh || uintptr_t(game)!=0x400000 || !gtaVersion(a.nFileSizeLow,entry,stamp,image)) {
        log("GTA incompatível. Confira tamanho, entrada, dataPE, imagem e base do executável."); return false;
    }
    if (entry==0x424570 && !hasReference(deviceSlot)) {
        log("GTA 00424570 sem referência ao dispositivo D3D9. Ajustes desativados."); return false;
    }
    log("GTA 1.0 US reconhecido.");
    HMODULE samp=nullptr;
    for (int i=0;i<240 && !stop.load();++i) {
        samp=GetModuleHandleW(L"samp.dll");
        if (samp) break;
        Sleep(250);
    }
    if (!headers(samp,nt)) { log("samp.dll ausente ou PE inválido."); return false; }
    const auto version=sampVersion(nt.OptionalHeader.AddressOfEntryPoint,nt.FileHeader.TimeDateStamp);
    log("SA-MP=%s entrada=%08lX dataPE=%08lX",version ? version : "desconhecido",
        nt.OptionalHeader.AddressOfEntryPoint,nt.FileHeader.TimeDateStamp);
    if (opt.overlay && !prepareCommand(version,samp)) {
        log("Comando do chat incompatível. Use Ctrl+F11 com o jogo em foco se o painel estiver ativo.");
    }
    return version!=nullptr && !stop.load();
}

bool hasReference(DWORD target) {
    const auto game=GetModuleHandleW(nullptr);
    const auto base=reinterpret_cast<const BYTE*>(game);
    IMAGE_DOS_HEADER dos{};
    IMAGE_NT_HEADERS32 nt{};
    if (!headers(game,nt) || !read(base,dos) || nt.FileHeader.NumberOfSections>96) return false;
    auto table=base+dos.e_lfanew+sizeof nt;
    for (unsigned i=0;i<nt.FileHeader.NumberOfSections;++i) {
        IMAGE_SECTION_HEADER s{};
        if (!read(table+i*sizeof s,s)) return false;
        if (!(s.Characteristics&IMAGE_SCN_MEM_EXECUTE)) continue;
        const auto n=s.Misc.VirtualSize;
        if (s.VirtualAddress>=nt.OptionalHeader.SizeOfImage || n>nt.OptionalHeader.SizeOfImage-s.VirtualAddress) continue;
        std::array<BYTE,16384+6> buf{};
        for (DWORD off=0;off<n;off+=16384) {
            const DWORD count=std::min<DWORD>(DWORD(buf.size()),n-off);
            if (readAt(base+s.VirtualAddress+off,buf.data(),count) &&
                references({buf.data(),count},target)) return true;
        }
    }
    return false;
}
}
