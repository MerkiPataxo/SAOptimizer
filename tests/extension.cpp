#include "hooks/tasks.hpp"
#include "hooks/scene.hpp"
#include "hooks/prediction.hpp"
#include "hooks/ahead.hpp"
#include "hooks/hud.hpp"
#include <cstdio>
using namespace sa;
#define REQUIRE(expr) do {if(!(expr)) {printf("Falha %d %s\n",__LINE__,#expr);return 1;}} while(false)
int main() {
    scene::Loop disk{0x8b,0x0c,0xb5,0xf8,0x48,0xb7,0,0x51,0xe8,0xa3,0xf5,0xff,0xff,
        0xa1,0x40,0x68,0xb7,0,0x83,0xc4,4,0x46,0x3b,0xf0,0x7c,0xe6};
    scene::Loop relocated=disk;
    auto list=new DWORD[4]{8,12,16,20};std::memcpy(relocated.data()+3,&list,4);
    scene::List snapshot;
    REQUIRE(scene::compatible(disk,relocated) && snapshot.snapshot(relocated,4));
    delete[] list;
    REQUIRE(snapshot.entities[2]==16 && !snapshot.snapshot(relocated,4097));
    relocated[9]++;
    REQUIRE(!scene::compatible(disk,relocated));
    std::array<BYTE,64> entity{},matrix{};
    scene::Pose key{};key.load(entity.data());
    scene::Decision choice{key,{},3,4,true};
    REQUIRE(choice.matches(3,4,key,{}) && !choice.matches(3,5,key,{}) && !choice.matches(5,4,key,{}));
    auto ptr=matrix.data();std::memcpy(entity.data()+20,&ptr,4);key.load(entity.data());
    REQUIRE(!choice.matches(3,4,key,{}));
    choice.key=key;matrix[48]=1;key.load(entity.data());
    REQUIRE(!choice.matches(3,4,key,{}));
    choice.key=key;scene::Bounds bounds{};bounds.bytes[3]++;
    REQUIRE(!choice.matches(3,4,key,bounds));
    static tasks::Visibility visibility;
    static tasks::BroadPhase broad;
    static tasks::FxBatch batch;
    static spatial::Job serial,other;
    static prediction::Grid grid;
    static prediction::Distances distances;
    static planes::Plane data[1024]{};
    auto& pool=tasks::scheduler;
    pool.open(2);
    REQUIRE(pool.limit<=2);
    serial.camera.p[0]={1,0,0,-1};
    serial.count=4095;
    for(unsigned i=0;i<serial.count;++i) serial.spheres[i]={{float(i)-15,2,3},float(i%10)};
    other=serial;
    serial.run(spatial::scalar);
    visibility.run(other,spatial::scalar);
    for(unsigned i=0;i<serial.count;++i) {
        auto a=serial.table.get(serial.spheres[i]),b=other.table.get(other.spheres[i]);
        REQUIRE(bool(a)==bool(b));
        if(a) REQUIRE(a->margin==b->margin && a->distance==b->distance);
    }
    for(unsigned i=0;i<1024;++i) {
        int16_t coeff[4]={4096,0,0,int16_t(i%2?128:256)};
        std::memcpy(data[i].data,coeff,8);
    }
    broad.source.count=1024;broad.source.output=data;
    spatial::Sphere ball{{3,0,0},1};
    broad.valid=broad.start(ball);
    REQUIRE(broad.valid);
    for(unsigned i=0;i<1024;++i) REQUIRE(broad.skip(i,data+i,ball)==bool(i%2));
    data[1].data[0]=42;
    REQUIRE(!broad.skip(1,data+1,ball));
    ball.r=2;REQUIRE(!broad.skip(3,data+3,ball));
    for(int i=0;i<600;++i) batch.vertices[i].p={i%6<3?20.f:0.f,float(i),0};
    batch.vertices[0].p.x=-1;
    REQUIRE(batch.filter(600,serial.camera)==303);
    REQUIRE(batch.vertices[2].p.y==2 && batch.vertices[3].p.y==3 && batch.vertices[6].p.y==9);
    REQUIRE(!pool.limit || measure::splits>=3);
    printf("Trabalhos paralelos %u, auxiliares max %u\n",measure::splits.load(),pool.limit);
    pool.close();
    REQUIRE(!pool.limit);
    opt.distance=true;opt.grid=true;
    REQUIRE(distances.distance({},{3,4,0})==5 && distances.distance({},{3,4,0})==5);
    REQUIRE(measure::distances==1 && distances.distance({3,4,0},{3,4,0})==0);
    prediction::Item items[200]{};
    grid.add(42,{-1,-1,0},10);grid.add(42,{-1,-1,0},11);grid.add(50,{2000,0,0},10);
    REQUIRE(grid.query({},20,items)==1 && items[0].id==42 && grid.query({},10012,items)==0);
    REQUIRE(prediction::target({{1,2,0},{10,0,0},{1,0,0}}).x==56);
    REQUIRE(prediction::lifetime(true,10,12,30)>prediction::lifetime(false,10,12,30));
    ahead::Archive file{"a.img",0,0};ahead::Entry e{};e.sectors=3;
    ahead::Region r{};
    REQUIRE(!ahead::plan(e,file,r) && ahead::plan(e,file,r,true));
    e.state=2;REQUIRE(ahead::plan(e,file,r) && !ahead::plan(e,file,r,true));
    opt.guard=true;
    measure::Budget budget;
    for(int i=0;i<8;++i) budget.charge(1000,0,12);
    REQUIRE(!budget.allowed(50) && budget.allowed(5012));
    using hud::Mode;
    auto& b=measure::bench;measure::Result result{};
    REQUIRE(hud::command(Mode::hidden," benchmark ")==Mode::bench);
    for(int i=0;i<=300;++i) b.frame(i*10+1,1000);
    REQUIRE(hud::command(Mode::hidden,"stop")==Mode::bench);
    b.frame(4000,1000);
    REQUIRE(b.finish(result) && result.n==300 && result.low==100 && result.tail==100 && result.fps==100);
    REQUIRE(!b.finish(result));
    opt.benchmark=true;
    static measure::Benchmark automatic;
    for(int i=0;i<=12000;++i) automatic.frame(i*10+1,1000);
    REQUIRE(automatic.finish(result) && result.seconds==120);
    automatic.frame(200000,1000);REQUIRE(automatic.stage==measure::Ready);
    REQUIRE(hud::command(Mode::hidden,"resultado")==Mode::bench && hud::command(Mode::hidden,"custos")==Mode::costs);
    REQUIRE(hud::command(Mode::hidden,"diagnostico")==Mode::diagnostic && hud::command(Mode::hidden,"status")==Mode::status);
    puts("Extensoes CPU, streaming, comandos, guard e benchmark OK");
}
