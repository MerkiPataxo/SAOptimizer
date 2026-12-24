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
    opt.renderList=number(L"Engine",L"RenderListOptimization",0)==1;
    opt.transform=number(L"Engine",L"TransformCache",0)==1;
    opt.distance=number(L"Engine",L"DistanceCache",0)==1;
    opt.parallelVis=number(L"Engine",L"ParallelVisibility",0)==1;
    opt.grid=number(L"Engine",L"SpatialPartitioning",0)==1;
    opt.scheduler=number(L"Multicore",L"TaskScheduler",0)==1;
    opt.workers=std::min<DWORD>(8,number(L"Multicore",L"WorkerThreads",0));
    opt.tests=number(L"Multicore",L"ParallelCollisionTests",0)==1;
    opt.fxParallel=number(L"Multicore",L"ParallelParticles",0)==1;
    opt.objects=number(L"Rendering",L"ObjectBatching",0)==1;
    opt.gpu=number(L"Rendering",L"ObjectInstancing",0)==1;
    opt.occlusion=number(L"Rendering",L"OcclusionCulling",0)==1;
    opt.spatialIO=number(L"Streaming",L"SpatialPrediction",0)==1;
    opt.background=number(L"Streaming",L"BackgroundPreparation",0)==1;
    opt.smart=number(L"Streaming",L"SmartCache",0)==1;
    opt.benchmark=number(L"Diagnostics",L"AutoBenchmark",0)==1;
    opt.guard=number(L"Diagnostics",L"PerformanceGuard",0)==1;
    opt.visibility|=opt.parallelVis;
    opt.gpu&=opt.objects;
    opt.tests&=opt.scheduler;
    opt.fxParallel&=opt.scheduler;
    opt.spatialIO&=opt.asyncIO;
    opt.background&=opt.spatialIO;
    opt.smart&=opt.asyncIO;
    opt.predict|=opt.spatialIO;
    opt.affinity=number(L"CPU",L"AffinityMask",0);
    return true;
}
}
