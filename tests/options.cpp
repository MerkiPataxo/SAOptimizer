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
    if (!set(L"Engine",L"Profiler",L"1") || !set(L"Engine",L"Visibility",L"1") ||
        !set(L"Engine",L"Instancing",L"1") || !set(L"Memory",L"Adaptive",L"1") ||
        !set(L"Streaming",L"Predictive",L"1") || !parseOptions(name) ||
        !opt.profiler || !opt.visibility || !opt.simd || opt.instances || !opt.adaptive || !opt.predict) return 8;
    if (!set(L"Engine",L"SpriteBatch",L"1") || !set(L"Engine",L"SIMD",L"0") ||
        !set(L"Streaming",L"AsyncIO",L"0") || !set(L"Memory",L"Allocator",L"0") ||
        !parseOptions(name) || !opt.instances || opt.simd || opt.adaptive || opt.predict) return 9;
    if (!set(L"Engine",L"CollisionPlanes",L"1") || !parseOptions(name) || opt.collision) return 10;
    if (!set(L"CPU",L"Parallel",L"1") || !parseOptions(name) || !opt.collision || !opt.engine()) return 11;
    if (!set(L"Engine",L"RenderListOptimization",L"1")) return 12;
    if (!set(L"Engine",L"TransformCache",L"1")) return 12;
    if (!set(L"Engine",L"DistanceCache",L"1")) return 12;
    if (!set(L"Engine",L"ParallelVisibility",L"1")) return 12;
    if (!set(L"Engine",L"SpatialPartitioning",L"1")) return 12;
    if (!set(L"Multicore",L"TaskScheduler",L"1")) return 12;
    if (!set(L"Multicore",L"WorkerThreads",L"3")) return 12;
    if (!set(L"Multicore",L"ParallelCollisionTests",L"1")) return 12;
    if (!set(L"Multicore",L"ParallelParticles",L"1")) return 12;
    if (!set(L"Rendering",L"ObjectBatching",L"1")) return 12;
    if (!set(L"Rendering",L"ObjectInstancing",L"1")) return 12;
    if (!set(L"Rendering",L"OcclusionCulling",L"1")) return 12;
    if (!set(L"Streaming",L"SpatialPrediction",L"1")) return 12;
    if (!set(L"Streaming",L"BackgroundPreparation",L"1")) return 12;
    if (!set(L"Streaming",L"SmartCache",L"1")) return 12;
    if (!set(L"Diagnostics",L"AutoBenchmark",L"1")) return 12;
    if (!set(L"Diagnostics",L"PerformanceGuard",L"1")) return 12;
    if (!set(L"Streaming",L"AsyncIO",L"1") || !parseOptions(name) || opt.workers!=3 ||
        !opt.renderList ||
        !opt.transform ||
        !opt.distance ||
        !opt.parallelVis ||
        !opt.grid ||
        !opt.scheduler ||
        !opt.tests ||
        !opt.fxParallel ||
        !opt.objects ||
        !opt.gpu ||
        !opt.occlusion ||
        !opt.spatialIO ||
        !opt.background ||
        !opt.smart ||
        !opt.benchmark ||
        !opt.guard) return 13;
    if (!set(L"Multicore",L"TaskScheduler",L"0") || !parseOptions(name) || opt.tests || opt.fxParallel) return 14;
    if (!set(L"Safe",L"ModoSeguro",L"1") || !parseOptions(name) || !opt.safe || opt.overlay || opt.allocator || opt.asyncIO || opt.parallel || opt.engine()) return 6;
    if (!DeleteFileW(name)) return 7;
    puts("INI, opcoes independentes e modo seguro OK");
    return 0;
}
