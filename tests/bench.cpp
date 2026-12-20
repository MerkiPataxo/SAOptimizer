#include "hooks/spatial.hpp"
#include <cstdio>
#include <cstdlib>
using namespace sa::spatial;
static constexpr unsigned tiles=512;
static std::array<Tile,tiles> points;
static volatile double result{};
static double timeBlock(Kernel run,Camera& camera) {
    LARGE_INTEGER start{},end{},freq{};
    QueryPerformanceFrequency(&freq);
    QueryPerformanceCounter(&start);
    for(int i=0;i<200;++i) {
        camera.p[1].w=float(i)*.1f;
        for(auto& p:points) run(camera,p);
    }
    QueryPerformanceCounter(&end);
    double total=0;
    for(auto& p:points) for(int i=0;i<8;++i) total+=p.margin[i]+p.distance[i];
    result=total;
    return 1e6*double(end.QuadPart-start.QuadPart)/freq.QuadPart/200.;
}
int main() {
    if (!IsProcessorFeaturePresent(PF_XMMI64_INSTRUCTIONS_AVAILABLE)) return 2;
    Camera c{};c.eye={15,-4,1};
    c.p[0]={1,-1,0,0};c.p[1]={-1,-1,0,0};c.p[2]={0,-1,1,0};
    c.p[3]={0,-1,-1,0};c.p[4]={0,-1,0,.5f};c.p[5]={0,1,0,-500};
    std::srand(7);
    for(auto& t:points) for(int i=0;i<8;++i) t.set(i,{{float(rand()%2000-1000),float(rand()%1500),float(rand()%400-200)},float(1+rand()%100)});
    const Kernel modes[]={scalar,sse,select(true)};
    const char* label[]={"scalar","SSE2",modes[2]==avx?"AVX2":"auto"};
    std::array<double,9> runs[3]{};
    for(auto k:modes) timeBlock(k,c);
    for(unsigned round=0;round<9;++round) {
        double reference=0;
        for(unsigned j=0;j<3;++j) {
            unsigned m=(j+round)%3;
            runs[m][round]=timeBlock(modes[m],c);
            if (!j) reference=result;
            if (std::abs(result-reference)>.01) return 3;
        }
    }
    for(unsigned i=0;i<3;++i) {
        auto& r=runs[i];std::sort(r.begin(),r.end());
        printf("%s 4096 spheres us: min=%.2f median=%.2f max=%.2f\n",label[i],r.front(),r[4],r.back());
    }
}
