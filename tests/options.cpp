#include "plugin.hpp"
#include <cstdio>
int main() {
    using namespace sa;
    wchar_t dir[MAX_PATH]{},name[MAX_PATH]{};
    if (!GetTempPathW(MAX_PATH,dir) || !GetTempFileNameW(dir,L"SAO",0,name)) return 1;
    auto set=[&](const wchar_t* group,const wchar_t* key,const wchar_t* value) {
        return WritePrivateProfileStringW(group,key,value,name)!=FALSE;
    };
    if (!parseOptions(name) || !opt.safe || opt.overlay || opt.allocator || opt.asyncIO || opt.parallel) return 2;
    if (!set(L"Display",L"Overlay",L"1") || !set(L"Memory",L"Allocator",L"1") || !set(L"Streaming",L"AsyncIO",L"1") ||
        !set(L"CPU",L"Parallel",L"1") || !set(L"Safe",L"ModoSeguro",L"0")) return 3;
    if (!parseOptions(name) || opt.safe || !opt.overlay || !opt.allocator || !opt.asyncIO || !opt.parallel || opt.cache) return 4;
    if (!set(L"CPU",L"Parallel",L"0") || !parseOptions(name) || opt.parallel || !opt.allocator || !opt.asyncIO) return 5;
    if (!set(L"Safe",L"ModoSeguro",L"1") || !parseOptions(name) || !opt.safe || opt.overlay || opt.allocator || opt.asyncIO || opt.parallel) return 6;
    if (!DeleteFileW(name)) return 7;
    puts("INI, opcoes independentes e modo seguro OK");
    return 0;
}
