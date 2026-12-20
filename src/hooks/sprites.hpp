#pragma once
#include "engine.hpp"
namespace sa::engine::sprites {
constexpr unsigned limit=128;
struct Vertex {float x,y,z,rhw;DWORD color;float u,v;};
struct Instance {float x[4],y[4],u[4],v[4],z,rhw;DWORD color;};
static_assert(sizeof(Vertex)==28 && sizeof(Instance)==76);
inline bool pack(const Vertex* v,Instance& a) {
    if (!(v[0].rhw>0 && v[0].rhw<10000 && v[0].z>=0 && v[0].z<=1)) return false;
    for (int j=0;j<4;++j) {
        if (v[j].color!=v[0].color || v[j].z!=v[0].z || v[j].rhw!=v[0].rhw ||
            !std::isfinite(v[j].x) || !std::isfinite(v[j].y)) return false;
        a.x[j]=v[j].x;a.y[j]=v[j].y;a.u[j]=v[j].u;a.v[j]=v[j].v;
    }
    a.color=v[0].color;a.z=v[0].z;a.rhw=v[0].rhw;return true;
}
struct Buffer {
    Vertex vertices[limit*4]{};
    uint16_t indices[limit*6]{};
    unsigned used{};
    uintptr_t texture{},depth{};
    bool known{};
    Buffer() {
        constexpr unsigned idx[]={0,1,2,0,2,3};
        for(unsigned i=0;i<limit;++i) for(unsigned j=0;j<6;++j)
            indices[6*i+j]=uint16_t(i*4+idx[j]);
    }
    void invalidate() {texture=0;known=false;}
    bool textured() const {return texture!=0;}
    bool changed(int key,uintptr_t value) {
        if (key==1) {bool diff=texture!=value;texture=value;return diff;}
        if (key==6) {bool diff=!known || depth!=value;depth=value;known=true;return diff;}
        return true;
    }
    void add(const Vertex* v) {if(used<limit) {std::memcpy(vertices+used*4,v,sizeof(Vertex)*4);++used;}}
};
inline constexpr char shader[]=R"(
float4 view : register(c0);
struct Output {float4 pos : POSITION;float4 color : COLOR0;float2 uv : TEXCOORD0;};
Output main(float4 k:POSITION,float4 x:TEXCOORD0,float4 y:TEXCOORD1,
    float4 u:TEXCOORD2,float4 v:TEXCOORD3,float2 z:TEXCOORD4,float4 tint:COLOR0) {
    Output o;
    float2 xy=float2(dot(x,k),dot(y,k))*view.xy+view.zw;
    o.pos=float4(xy,z.x,1.0)/z.y;
    o.uv=float2(dot(u,k),dot(v,k));
    o.color=tint;
    return o;
}
)";
}
