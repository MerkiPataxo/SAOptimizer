#include "hooks/planes.hpp"
#include <cstdio>

using namespace sa::planes;
static DWORD owner;
static std::atomic_uint secondary;
static bool corrupt{};
static unsigned originals{},allocations{};
static std::array<Plane,65536> storage;
static std::array<Triangle,65535> triangles;
static std::array<Vertex,256> vertices;

static void* __cdecl allocate(unsigned size,unsigned hint) {
    if (hint!=0) std::abort();
    ++allocations;
    if (size>sizeof storage || size%sizeof(Plane)) return nullptr;
    auto end=size/sizeof(Plane)-1;
    storage[end].data[0]=0xad;
    return storage.data();
}
static void __fastcall compute(Plane* dest,void*,const Vertex* v,const Triangle* t) {
    const bool other=GetCurrentThreadId()!=owner;
    if (other) ++secondary;
    std::memcpy(dest->data,t,8);
    dest->data[8]=uint8_t(v[t->a].x+(other && corrupt));
    dest->padding=other?77:0;
}
static void __fastcall original(Data* data,void*) {
    ++originals;
    data->output=static_cast<Plane*>(allocate((data->count+1u)*sizeof(Plane),0));
    for (unsigned i=0;i<data->count;++i)
        compute(data->output+i,nullptr,data->vertices,data->triangles+i);
}
static bool valid(const Data& data) {
    if (data.output!=storage.data() || storage[data.count].data[0]!=0xad) return false;
    for (unsigned i=0;i<data.count;++i) {
        Plane expected{};
        compute(&expected,nullptr,vertices.data(),triangles.data()+i);
        if (std::memcmp(data.output[i].data,expected.data,9)) return false;
    }
    return true;
}
int main() {
    Budget budget{};
    if (!budget.keep(10,11) || !budget.keep(10,9) || !budget.keep(10,10) ||
        budget.keep(10,12) || budget.keep(0,1)) return 9;
    owner=GetCurrentThreadId();
    for (unsigned i=0;i<vertices.size();++i) vertices[i].x=int16_t(i);
    for (unsigned i=0;i<triangles.size();++i) triangles[i]={uint16_t(i%256),2,3,uint16_t(i)};
    Data data{};
    data.vertices=vertices.data();data.triangles=triangles.data();
    Builder builder;
    auto test=[&](unsigned count,Result expected) {
        data.count=uint16_t(count);
        data.output=nullptr;
        std::memset(storage.data(),0xfa,(count+1)*sizeof(Plane));
        auto before=allocations;
        auto result=builder.build(&data,reinterpret_cast<Original>(&original),allocate,
            reinterpret_cast<Calculate>(&compute));
        return result==expected && allocations==before+1 && valid(data);
    };
    if (!test(2048,Result::original) || !builder.open()) return 1;
    if (!test(0,Result::original) || !test(1023,Result::original) || secondary) return 2;
    for (unsigned n:{1024u,1025u,32767u}) if (!test(n,Result::verified)) return 3;
    if (!secondary || originals!=6 || builder.disabled) return 4;
    for (unsigned i=3;i<32;++i) if (!test(1024+i*101,Result::split)) return 5;
    if (originals!=6) return 6;
    corrupt=true;
    if (!test(4097,Result::mismatch) || !builder.disabled) return 7;
    auto before=secondary.load();
    if (!test(2048,Result::original) || originals!=8 || secondary!=before) return 8;
    builder.close();
    Builder limits;
    if (!limits.open()) return 13;
    for (auto n:{32768u,65535u}) {
        data.count=uint16_t(n);
        data.output=nullptr;
        const auto started=secondary.load();
        auto result=limits.build(&data,reinterpret_cast<Original>(&original),allocate,
            reinterpret_cast<Calculate>(&compute));
        if (result!=Result::original || secondary!=started || limits.trials!=0) return 14;
    }
    limits.close();
    data.count=2048;
    corrupt=false;
    Builder slow;
    if (!slow.open()) return 10;
    for (unsigned i=0;i<3;++i) {
        data.output=nullptr;
        auto result=slow.build(&data,reinterpret_cast<Original>(&original),allocate,
            reinterpret_cast<Calculate>(&compute),[]()->int64_t {static int64_t t=0;return ++t;});
        if (!valid(data) || result!=(i==2?Result::slower:Result::verified)) return 11;
    }
    if (!slow.disabled) return 12;
    slow.close();
    std::printf("Planos: 29 lotes, %u calculos auxiliares, divergencia isolada OK\n",before);
}
