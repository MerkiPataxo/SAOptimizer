#pragma once
#include "plugin.hpp"
#include <cstring>

namespace sa::commands {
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

enum Status { waiting, addFps, addAlias, fps, alias, occupied, full, invalid, unavailable, rejected };
inline Status select(const Input& input,Callback own) noexcept {
    if (input.count<0 || input.count>144) return invalid;
    if (!input.count || !input.edit || !input.dialog || !input.device) return waiting;
    bool taken=false,alt=false;
    for (int i=0;i<input.count;++i) {
        const auto name=input.names[i];
        if (!_strnicmp(name,"fps",33)) {
            if (input.handlers[i]==own) return fps;
            taken=true;
        } else if (!_strnicmp(name,"saofps",33)) {
            if (input.handlers[i]==own) return alias;
            alt=true;
        }
    }
    if (taken && alt) return occupied;
    if (input.count>=143) return full;
    return taken ? addAlias : addFps;
}
}
