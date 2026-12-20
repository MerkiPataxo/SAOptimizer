#include "spatial.hpp"
#include <intrin.h>
#include <immintrin.h>
namespace sa::spatial {
void scalar(const Camera& c,Tile& t) {
    for(int i=0;i<8;++i) {
        float q=-1.e30f;
        for(auto p:c.p) q=std::max(q,((t.x[i]*p.x+t.y[i]*p.y)+t.z[i]*p.z)+p.w);
        t.margin[i]=q-t.r[i];
        float x=t.x[i]-c.eye.x,y=t.y[i]-c.eye.y,z=t.z[i]-c.eye.z;
        t.distance[i]=x*x+y*y+z*z;
    }
}
void sse(const Camera& c,Tile& t) {
    for(int i=0;i<8;i+=4) {
        auto x=_mm_load_ps(t.x+i),y=_mm_load_ps(t.y+i),z=_mm_load_ps(t.z+i);
        auto q=_mm_set1_ps(-1.e30f);
        for(auto p:c.p) {
            auto r=_mm_add_ps(_mm_mul_ps(x,_mm_set1_ps(p.x)),_mm_mul_ps(y,_mm_set1_ps(p.y)));
            r=_mm_add_ps(r,_mm_mul_ps(z,_mm_set1_ps(p.z)));
            q=_mm_max_ps(q,_mm_add_ps(r,_mm_set1_ps(p.w)));
        }
        _mm_store_ps(t.margin+i,_mm_sub_ps(q,_mm_load_ps(t.r+i)));
        x=_mm_sub_ps(x,_mm_set1_ps(c.eye.x));
        y=_mm_sub_ps(y,_mm_set1_ps(c.eye.y));
        z=_mm_sub_ps(z,_mm_set1_ps(c.eye.z));
        _mm_store_ps(t.distance+i,_mm_add_ps(_mm_add_ps(_mm_mul_ps(x,x),_mm_mul_ps(y,y)),_mm_mul_ps(z,z)));
    }
}
#ifdef __clang__
__attribute__((target("xsave")))
#endif
static bool vectorState() {return (_xgetbv(0)&6)==6;}
Kernel select(bool simd) {
    if (!simd) return scalar;
    int r[4]{};__cpuid(r,0);
    const int maxLeaf=r[0];__cpuid(r,1);
    const bool sse2=(r[3]&(1<<26))!=0;
    if (maxLeaf>=7 && (r[2]&0x18000000)==0x18000000 && vectorState()) {
        __cpuidex(r,7,0);
        if (r[1]&32) return avx;
    }
    return sse2?sse:scalar;
}
}
