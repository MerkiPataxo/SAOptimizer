#include "hooks/sprites.hpp"
#include "hooks/hud.hpp"
#include "hooks/raster.hpp"
#include <cstdio>
#include <cstdlib>
#include <cstdarg>
using namespace sa;
namespace sa {
void log(const char* fmt,...) noexcept {
    va_list args;va_start(args,fmt);vprintf(fmt,args);va_end(args);puts("");
}
}
#define CHECK(x) do {if(!(x)){printf("Falha: %d\n",__LINE__);return 1;}}while(0)
int main() {
    using namespace spatial;
    using namespace engine::sprites;
    using namespace hud;
    namespace fx=sa::engine::fx;
    fx::Code head{0xe9,0xc9,0x66,0xf6,0xff,0xe9,0x46,0xac,0,0};
    fx::Code bridge{0xb9,0x80,0xae,0xa9,0,0xe9,0x2d,0x99,9,0};
    CHECK(fx::originalRoute(head,bridge));
    for (auto* part:{&head,&bridge}) for (auto& byte:*part) {
        byte^=1;
        CHECK(!fx::originalRoute(head,bridge));
        byte^=1;
    }
    raster::Code site{0xe8,0x18,0xce,0,0,0x83,0xc4,12},fn{0xa1,0x24,0x7b,0xc9,0};
    CHECK(raster::compatible(site,site,fn,fn));
    auto changed=site;
    ++changed[1];
    CHECK(!raster::compatible(site,changed,fn,fn));
    CHECK(!raster::compatible(changed,changed,fn,fn));
    auto other=fn;other[0]=0xe9;
    CHECK(!raster::compatible(site,site,fn,other));
    CHECK(!raster::compatible(site,site,other,other));
    for (bool active:{true,false}) for (bool success:{true,false}) {
        int order=0;
        int* result=success?&order:nullptr;
        auto value=raster::submit([&]{if (++order!=1) std::abort();return active;},
            [&]{if (++order!=2) std::abort();return result;},
            [&](bool ok){if (++order!=3 || ok!=success) std::abort();});
        CHECK(value==result && order==(active?3:2));
    }
    CHECK(command(Mode::hidden,"profiler")==Mode::profiler);
    CHECK(command(Mode::profiler,"")==Mode::hidden);
    CHECK(select(false)==scalar);
    View v{};v.nearZ=.1f;v.farZ=1000;
    v.transform[0].axis.x=v.transform[1].axis.y=v.transform[2].axis.z=1;
    v.normal[0]={.70710678f,-.70710678f,0};v.normal[1]={-.70710678f,-.70710678f,0};
    v.normal[2]={0,-.70710678f,.70710678f};v.normal[3]={0,-.70710678f,-.70710678f};
    CHECK(v.valid());
    auto k=select(true);auto c=planes(v);
    Tile t{};
    t.set(0,{{1,50,0},2});t.set(1,{{500,50,0},1});t.set(2,{{0,1020,0},1});
    t.set(3,{{0,-10,0},1});k(c,t);
    CHECK(t.margin[0]<0 && t.margin[1]>0 && t.margin[2]>0 && t.margin[3]>0);
    CHECK(t.distance[0]==2501);
    for (unsigned b=0;b<8192;++b) {
        for(int i=0;i<8;++i) {
            auto num=[](){return (std::rand()%20001-10000)*.125f;};
            t.set(i,{{num(),num(),num()},float(i+1)});
        }
        Tile a=t,basic=t;
        scalar(c,a);sse(c,basic);k(c,t);
        for(int i=0;i<8;++i) {
            CHECK(std::abs(t.margin[i]-a.margin[i])<.001 && std::abs(basic.margin[i]-a.margin[i])<.001);
            CHECK(t.distance[i]==a.distance[i] && basic.distance[i]==a.distance[i]);
        }
    }
    static Job job;
    job.camera=c;job.count=9;job.spheres[8]={{11,20,0},2};job.run(k);
    CHECK(job.table.get(job.spheres[8]) && !job.table.get({{11,20,0},3}));
    job.table.reset();CHECK(!job.table.get(job.spheres[8]));
    Motion motion{{0,0,0},{20,0,0},{1,0,0}};
    CHECK(priority(motion,{10,0,0},0,0,false)>priority(motion,{-10,0,0},0,0,false));
    CHECK(priority(motion,{-10,0,0},0,0,true)>priority(motion,{10,0,0},0,0,false));
    CHECK(cacheLimit(100,100,1,1,0)==0);
    CHECK(cacheLimit(1ull<<31,1ull<<31,1,800,2u<<20)==(2u<<20));
    Buffer buf;
    engine::sprites::Vertex q[4]{};Instance item{};
    for(int i=0;i<4;++i) {q[i].x=float(i);q[i].rhw=.01f;q[i].color=0xffabcdef;}
    CHECK(pack(q,item) && item.x[3]==3);
    q[1].color=1;CHECK(!pack(q,item));
    CHECK(buf.changed(1,22) && !buf.changed(1,22) && buf.changed(1,23));
    CHECK(buf.changed(6,0) && !buf.changed(6,0) && buf.changed(6,1));
    for(unsigned i=0;i<limit+3;i++) buf.add(q);
    CHECK(buf.used==limit && buf.indices[limit*6-1]==limit*4-1);
    static Batch batch;
    opt.profiler=true;engine::Profile p{};p.valid=1023;
    batch.profile(p,true);
    CHECK(batch.count>300 && batch.count<batch.vertices.size());
    for(unsigned i=0;i<batch.count;i++) CHECK(batch.vertices[i].x<325 && batch.vertices[i].y<217);
    CHECK(engine::verifySpriteSequence());
    engine::spriteInit();
    printf("65536 esferas, cache, fila, luzes e painel OK. SIMD=%s\n",k==avx?"AVX2":k==sse?"SSE2":"scalar");
    return 0;
}
