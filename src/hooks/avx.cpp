#include "spatial.hpp"
#include <immintrin.h>
namespace sa::spatial {
void avx(const Camera& c,Tile& t) {
    auto x=_mm256_load_ps(t.x),y=_mm256_load_ps(t.y),z=_mm256_load_ps(t.z);
    auto q=_mm256_set1_ps(-1.e30f);
    for(auto p:c.p) {
        auto r=_mm256_add_ps(_mm256_mul_ps(x,_mm256_set1_ps(p.x)),_mm256_mul_ps(y,_mm256_set1_ps(p.y)));
        r=_mm256_add_ps(r,_mm256_mul_ps(z,_mm256_set1_ps(p.z)));
        q=_mm256_max_ps(q,_mm256_add_ps(r,_mm256_set1_ps(p.w)));
    }
    _mm256_store_ps(t.margin,_mm256_sub_ps(q,_mm256_load_ps(t.r)));
    x=_mm256_sub_ps(x,_mm256_set1_ps(c.eye.x));
    y=_mm256_sub_ps(y,_mm256_set1_ps(c.eye.y));
    z=_mm256_sub_ps(z,_mm256_set1_ps(c.eye.z));
    _mm256_store_ps(t.distance,_mm256_add_ps(_mm256_add_ps(_mm256_mul_ps(x,x),_mm256_mul_ps(y,y)),_mm256_mul_ps(z,z)));
    _mm256_zeroupper();
}
}
