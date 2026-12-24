#pragma once
#include "plugin.hpp"
#include <bit>
#include <cstring>
namespace sa::spatial {
struct Point {
    float x,y,z;
    bool operator==(const Point&) const=default;
    bool valid() const {return std::abs(x)<50000 && std::abs(y)<50000 && std::abs(z)<50000;}
};
struct Sphere {Point center;float r;bool operator==(const Sphere&) const=default;};
struct Basis {Point axis;float pad;};
struct View {
    Basis transform[4];
    Point normal[4];
    float nearZ,farZ;
    Point eye;
    bool valid() const {
        if (!eye.valid() || !(nearZ>=0 && nearZ<farZ && farZ<100000)) return false;
        for (const auto& p:normal) {
            float d=p.x*p.x+p.y*p.y+p.z*p.z;
            if (!(d>.99f && d<1.01f) || (p.x!=0 && p.z!=0)) return false;
        }
        for (auto p:transform) if (!p.axis.valid()) return false;
        return true;
    }
};
struct Plane {float x,y,z,w;};
struct Camera {Plane p[6];Point eye;};
inline Camera planes(const View& v) {
    Camera c{};c.eye=v.eye;
    for(int j=0;j<6;++j) {
        auto n=j<4?v.normal[j]:Point{0,j==4?-1.f:1.f,0};
        auto dot=[&](Point r){return r.x*n.x+r.y*n.y+r.z*n.z;};
        c.p[j]={dot(v.transform[0].axis),dot(v.transform[1].axis),dot(v.transform[2].axis),
            dot(v.transform[3].axis)+(j==4?v.nearZ:j==5?-v.farZ:0)};
    }
    return c;
}
struct alignas(32) Tile {
    float x[8],y[8],z[8],r[8],margin[8],distance[8];
    void set(int i,Sphere s) {x[i]=s.center.x;y[i]=s.center.y;z[i]=s.center.z;r[i]=s.r;}
};
using Kernel=void(*)(const Camera&,Tile&);
void scalar(const Camera&,Tile&);
void sse(const Camera&,Tile&);
void avx(const Camera&,Tile&);
Kernel select(bool simd);
struct Entry {Sphere sphere;float margin,distance;};
struct Table {
    static constexpr unsigned size=4096;
    std::array<Entry,size> items{};
    std::array<unsigned,size> tags{};
    unsigned epoch=1;
    void reset() {if (++epoch==0) {tags.fill(0);epoch=1;}}
    static unsigned slot(Sphere s) {
        unsigned h=std::bit_cast<unsigned>(s.center.x)*0x9e3779b1u;
        h^=std::bit_cast<unsigned>(s.center.y)*0x7feb352du;
        h^=std::bit_cast<unsigned>(s.center.z)*0x85ebca77u;
        return (h^(h>>16))&(size-1);
    }
    void put(Entry e) {auto k=slot(e.sphere);items[k]=e;tags[k]=epoch;}
    const Entry* get(Sphere s) const {
        auto k=slot(s);
        return tags[k]==epoch && items[k].sphere==s ? &items[k]:nullptr;
    }
};
struct Job {
    Camera camera{};
    unsigned count{};
    std::array<Sphere,4096> spheres{};
    Table table;
    void run(Kernel kernel) {
        table.reset();
        Tile t{};
        for(unsigned i=0;i<count;i+=8) {
            const unsigned n=std::min(8u,count-i);
            for(unsigned j=0;j<n;++j) t.set(j,spheres[i+j]);
            kernel(camera,t);
            for(unsigned j=0;j<n;++j) table.put({spheres[i+j],t.margin[j],t.distance[j]});
        }
    }
};
inline unsigned cacheLimit(uint64_t physical,uint64_t space,unsigned hits,unsigned misses,unsigned old) {
    if (space<(64u<<20) || physical<(128u<<20)) return 0;
    if (space<(192u<<20) || physical<(512u<<20)) return 128u<<10;
    if (hits+misses<16) return std::max(128u<<10,old/2);
    if (misses>hits/4) return std::min(2u<<20,old+(256u<<10));
    return std::max(256u<<10,old);
}
struct Motion {Point eye{},velocity{},forward{};};
inline float priority(const Motion& m,Point p,unsigned age,unsigned history,bool urgent,float length=-1) {
    Point d{p.x-m.eye.x,p.y-m.eye.y,p.z-m.eye.z};
    float l=length>=0?length:std::sqrt(d.x*d.x+d.y*d.y+d.z*d.z);
    float toward=(d.x*m.velocity.x+d.y*m.velocity.y+d.z*m.velocity.z)/std::max(l,1.f);
    float ahead=(d.x*m.forward.x+d.y*m.forward.y)/std::max(l,1.f);
    return (urgent?100000.f:0.f)+std::clamp(toward,-75.f,75.f)*1.5f+
           ahead*28.f-std::min(l,2000.f)*.25f+std::min(age,3000u)*.15f+std::min(history,8u)*2.f;
}
}
