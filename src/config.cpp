#include "plugin.hpp"
#include <cwchar>
#include <cerrno>
namespace sa {
bool configure(HMODULE self) {
    wchar_t path[1024]{};
    const DWORD n=GetModuleFileNameW(self,path,1024);
    if (!n || n>=1024) return false;
    const auto cut=wcsrchr(path,L'\\');
    if (!cut) return false;
    folder.assign(path, size_t(cut-path)+1);
    return parseOptions(folder+L"SAOptimizer.ini");
}
bool parseOptions(const std::wstring& name) {
    opt=Options{};
    auto number=[&](const wchar_t* group,const wchar_t* key,DWORD fallback) {
        wchar_t value[64]{};
        const auto count=GetPrivateProfileStringW(group,key,L"",value,64,name.c_str());
        if (!count || count==63 || value[0]==L'-') return fallback;
        wchar_t* end=nullptr;
        errno=0;
        const auto x=wcstoul(value,&end,0);
        return errno || end==value || *end ? fallback : DWORD(x);
    };
    opt.safe=number(L"Safe",L"ModoSeguro",1)!=0;
    opt.log=number(L"Debug",L"Log",1)!=0;
    if (opt.safe) return true;
    opt.overlay=number(L"Display",L"Overlay",0)==1;
    opt.stats=opt.log && number(L"Debug",L"Frametime",0)==1;
    opt.streaming=opt.log && number(L"Streaming",L"Monitor",0)==1;
    opt.cache=number(L"D3D9",L"StateCache",0)==1;
    opt.timer=number(L"Limiter",L"Timer1ms",0)==1;
    const auto fps=number(L"Limiter",L"FPS",0);
    opt.fps=fps>=20 && fps<=360 ? fps : 0;
    opt.priority=number(L"CPU",L"AboveNormal",0)==1;
    opt.parallel=number(L"CPU",L"Parallel",0)==1;
    opt.allocator=number(L"Memory",L"Allocator",0)==1;
    opt.asyncIO=number(L"Streaming",L"AsyncIO",0)==1;
    opt.profiler=number(L"Engine",L"Profiler",0)==1;
    opt.collision=opt.parallel && number(L"Engine",L"CollisionPlanes",0)==1;
    opt.visibility=number(L"Engine",L"Visibility",0)==1;
    opt.simd=number(L"Engine",L"SIMD",1)==1;
    opt.batches=number(L"Engine",L"SpriteBatch",0)==1;
    opt.instances=opt.batches && number(L"Engine",L"Instancing",0)==1;
    opt.adaptive=opt.allocator && number(L"Memory",L"Adaptive",0)==1;
    opt.predict=opt.asyncIO && number(L"Streaming",L"Predictive",0)==1;
    opt.affinity=number(L"CPU",L"AffinityMask",0);
    return true;
}
}
