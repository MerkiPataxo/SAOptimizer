#include "hooks/hud.hpp"
#include <cstdio>
using namespace sa::hud;
int main() {
    if (command(Mode::hidden,"")!=Mode::fps || command(Mode::fps," ")!=Mode::hidden ||
        command(Mode::hidden," detalhes  ")!=Mode::details ||
        command(Mode::details,"simples")!=Mode::fps || command(Mode::details,"off")!=Mode::hidden ||
        command(Mode::fps,"outro")!=Mode::fps || command(Mode::details,"")!=Mode::hidden) return 1;
    if (command(Mode::fps," motor ")!=Mode::motor || command(Mode::motor,"off")!=Mode::hidden) return 8;
    sa::engine::Profile p{};
    sa::opt.profiler=true;
    static Batch panel;
    for (auto mask:{0u,16383u}) {
        p.valid=mask;p.planeWorker=mask!=0;
        p.checkedModels=p.splitModels=p.triangles=~0u;
        for (auto& c:p.calls) c=~0u;
        for (auto& t:p.detail) t=1234.5;
        panel.motor(p,true);
        if (panel.count<=300 || panel.count>=panel.vertices.size()) return 9;
        for (unsigned i=0;i<panel.count;++i)
            if (panel.vertices[i].x>324 || panel.vertices[i].y>216) return 10;
    }
    Meter m{};
    unsigned changes=0;
    for(int i=0;i<=600;++i) changes+=m.add(1+i*1000,60000,false);
    if (m.fps!=60 || changes!=20 || m.n || m.low || std::abs(m.mean-1000./60)>.001) return 2;
    m=Meter{};
    for(int i=0;i<=120;++i) m.add(1+i*1000,60000,true);
    if (std::abs(m.low-60)>.01 || m.fps!=60) return 3;
    static Batch b;
    b.build(m,{},false);
    const auto simple=b.count;
    if (simple<12 || simple%6) return 4;
    std::array<DWORD,112*26> image{};
    if (!b.raster(image.data(),112,112,26) || image[0]!=0xff101619 ||
        std::count(image.begin(),image.end(),0xff86ffbd)<20 || b.raster(image.data(),111,112,26)) return 7;
    m.fps=9999;m.mean=999.99;m.low=9999.99;
    b.build(m,{100,100,4095,{true,true,true,999999,999999,2097152}},true);
    if (b.count<=simple || b.count>=b.vertices.size() || b.count%6) return 5;
    for(unsigned i=0;i<b.count;++i) {
        auto& v=b.vertices[i];
        if (v.x<0 || v.x>324 || v.y<0 || v.y>136 || v.w!=1) return 6;
    }
    std::printf("Comandos, 60 FPS simulados, 20 atualizacoes em 10 s, vertices: %u / %u\n",simple,b.count);
    return 0;
}
