#pragma once
#include "plugin.hpp"
#include "measure.hpp"
#include "engine.hpp"
#include <cstring>
#include <cstdio>
#include <string_view>

namespace sa::hud {
enum class Mode { hidden, fps, details, profiler, motor, bench, status, costs, diagnostic };
inline std::atomic<Mode> requested{Mode::hidden};
inline Mode cycle(Mode mode,bool profiler) noexcept {
    switch(mode) {
    case Mode::hidden: return Mode::fps;
    case Mode::fps: return Mode::details;
    case Mode::details: return profiler ? Mode::profiler : Mode::hidden;
    case Mode::profiler: return profiler ? Mode::motor : Mode::hidden;
    default: return Mode::hidden;
    }
}
inline Mode command(Mode mode,std::string_view s) noexcept {
    while (!s.empty() && s.front()==' ') s.remove_prefix(1);
    while (!s.empty() && s.back()==' ') s.remove_suffix(1);
    if (s.empty()) return mode==Mode::hidden ? Mode::fps : Mode::hidden;
    if (s=="benchmark" || s=="stop" || s=="resultado") {
        if (s!="resultado") measure::bench.request=s=="benchmark"?1:-1;
        return Mode::bench;
    }
    if (s=="status") return Mode::status;
    if (s=="custos") return Mode::costs;
    if (s=="diagnostico") return Mode::diagnostic;
    if (s=="motor") return Mode::motor;
    if (s=="profiler") return Mode::profiler;
    if (s=="detalhes") return Mode::details;
    if (s=="simples") return Mode::fps;
    if (s=="off") return Mode::hidden;
    return mode;
}

struct Meter {
    int64_t previous{},start{};
    unsigned frames{},fps{},n{};
    double mean{},low{};
    std::array<double,2048> intervals{};
    bool add(int64_t t,int64_t hz,bool full) noexcept {
        if (!previous || t<=previous) {previous=start=t;frames=n=0;return false;}
        if (full && n<intervals.size()) intervals[n++]=1000.*(t-previous)/hz;
        previous=t;
        ++frames;
        const auto elapsed=t-start;
        if (elapsed<hz/2) return false;
        mean=1000.*elapsed/(double(hz)*frames);
        fps=unsigned(1000./mean+0.5);
        start=t;frames=0;
        if (full && n>=100) {low=summarize({intervals.data(),n}).low;n=0;}
        return true;
    }
};
struct Info {
    int cpu=-1,gpu=-1,ram=-1;
    Activity activity{};
};
struct Vertex {float x,y,z,w;D3DCOLOR color;};
struct Batch {
    std::array<Vertex,12288> vertices{};
    unsigned count{};
    void rect(int x,int y,int width,int height,D3DCOLOR color) noexcept {
        if (count+6>vertices.size()) return;
        float l=x-.5f,t=y-.5f,r=l+width,b=t+height;
        Vertex a{l,t,0,1,color},c{r,b,0,1,color};
        vertices[count++]=a;vertices[count++]={r,t,0,1,color};vertices[count++]=c;
        vertices[count++]=a;vertices[count++]=c;vertices[count++]={l,b,0,1,color};
    }
    bool raster(DWORD* target,int stride,unsigned width,unsigned height) const {
        if (!target || stride<int(width) || count%6) return false;
        for (unsigned i=0;i<count;i+=6) {
            const auto& a=vertices[i];const auto& c=vertices[i+2];
            int left=int(a.x+.5f)-10,top=int(a.y+.5f)-10;
            int right=int(c.x+.5f)-10,bottom=int(c.y+.5f)-10;
            if (left<0 || top<0 || unsigned(right)>width || unsigned(bottom)>height ||
                right<left || bottom<top) return false;
            for (int y=top;y<bottom;++y) std::fill(target+y*stride+left,target+y*stride+right,a.color);
        }
        return true;
    }
    void line(int row,const char* s,D3DCOLOR color) noexcept {
        constexpr char alphabet[]="0123456789FPSLOWMCUGRABITDKH.%:-EVNJX";
        constexpr unsigned font[][5]={
            {62,65,65,65,62},{0,66,127,64,0},{98,81,73,73,70},{34,65,73,73,54},
            {24,20,18,127,16},{39,69,69,69,57},{62,73,73,73,50},{1,113,9,5,3},
            {54,73,73,73,54},{38,73,73,73,62},
            {127,9,9,9,1},{127,9,9,9,6},{38,73,73,73,50},{127,64,64,64,64},
            {62,65,65,65,62},{63,64,56,64,63},{127,2,12,2,127},{62,65,65,65,34},
            {63,64,64,64,63},{62,65,73,73,58},{127,9,25,41,70},{126,9,9,9,126},
            {127,73,73,73,54},{0,65,127,65,0},{1,1,127,1,1},{127,65,65,34,28},
            {127,8,20,34,65},{127,8,8,8,127},{0,96,96,0,0},{35,19,8,100,98},
            {0,54,54,0,0},{8,8,8,8,8},{127,73,73,73,65},{31,32,64,32,31},
            {127,2,4,8,127},{32,64,65,63,1},{99,20,8,20,99}
        };
        static_assert(std::size(font)==sizeof(alphabet)-1);
        for (int x=18;*s;++s,x+=12) {
            auto p=std::strchr(alphabet,*s);
            if (!p) continue;
            const auto& glyph=font[p-alphabet];
            for(int i=0;i<5;++i) {
                unsigned bits=glyph[i];
                for(int j=0;bits;++j,bits>>=1) {
                    if (!(bits&1)) continue;
                    int top=j;
                    while(bits&2) {bits>>=1;++j;}
                    rect(x+i*2,16+row*20+top*2,2,(j-top+1)*2,color);
                }
            }
        }
    }
    void diagnostics(Mode mode) {
        using namespace measure;
        count=0;rect(10,10,314,206,0xff101619);
        auto value=[&](int i,const char* label,double n,int decimals=0) {
            char s[26]{};
            std::snprintf(s,sizeof s,"%s %.*f",label,decimals,n);
            line(i,s,0xffeffafa);
        };
        if (mode==Mode::bench) {
            line(0,"BENCHMARK",0xff86ffbd);
            auto stage=bench.stage.load();
            if (stage==Running) {
                value(1,"SEGUNDOS",bench.seconds);value(2,"FRAMES",bench.samples);
                line(4,"USE FPS STOP",0xffeffafa);
            } else if (stage==Ready) {
                auto r=bench.snapshot();
                value(1,"SEGUNDOS",r.seconds,1);value(2,"FRAMES",r.n);
                value(3,"FPS MEDIO",r.fps,1);value(4,"1% LOW",r.low,1);
                value(5,"0.1% LOW",r.tail,1);value(6,"P99 MS",r.p99,2);
                value(7,"PIOR MS",r.worst,2);value(8,"ACIMA 33 MS",r.hitches);
            } else line(1,stage==Idle?"SEM CAPTURA":"CALCULANDO",0xffeffafa);
        } else if (mode==Mode::costs) {
            line(0,"CUSTO MEDIO US POR LOTE",0xff86ffbd);
            const char* names[]={"ESFERAS","COLISAO","PARTICULAS","OBJETOS","PREVISAO"};
            for(unsigned i=0;i<Total;++i) {
                auto n=costs[i].runs.load();
                if(n) value(i+1,names[i],double(costs[i].microseconds)/n,1);
                else line(i+1,"SEM AMOSTRA",0xffeffafa);
            }
            value(7,"PAUSAS",pauses);
        } else if (mode==Mode::status) {
            line(0,"REUSO E DESCARTES",0xff86ffbd);
            value(1,"LISTA",listed);value(2,"CENTROS",transformed);
            value(3,"DISTANCIAS",distances);value(4,"OCLUSAO",hidden);
            value(5,"PLANOS",avoided);value(6,"TRIANGULOS FX",culled);
            value(7,"LOTES LOD",groups);value(8,"INSTANCIAS",instances);
        } else {
            line(0,rasterMode?"RENDERWARE":"D3D9",0xff86ffbd);
            value(1,"CHAMADAS ATIVAS",routes);value(2,"AUXILIARES MAX",workers);
            value(3,"LOTES PARALELOS",splits);value(4,"CELULAS LIDAS",cells);
            value(5,"PREVISTOS",predicted);value(6,"LEITURAS EXTRAS",prepared);
            value(7,"FALHAS PRESENT",lost);value(8,"PAUSAS",pauses);
            value(9,"RECUOS GPU",rejected);
        }
    }
    void motor(const engine::Profile& p,bool ready) {
        count=0;rect(10,10,314,206,0xff101619);
        line(0,"MS POR FRAME   N EM 30",0xff86ffbd);
        if (!opt.profiler || !ready) {
            line(1,opt.profiler?"AGUARDE":"USE PROFILER 1",0xffeffafa);return;
        }
        constexpr const char* labels[]={"FX SIM","SETOR","DESLOC","PLANOS"};
        char text[64]{};
        for (unsigned i=0;i<engine::Details;++i) {
            if (p.valid&(1024u<<i)) std::snprintf(text,sizeof text,"%-7s %7.3F %u",labels[i],
                std::min(999.999,p.detail[i]),std::min(999999u,p.calls[i]));
            else std::snprintf(text,sizeof text,"%-7s --",labels[i]);
            line(1+i,text,0xffeffafa);
        }
        if (p.valid&(1u<<engine::Particles))
            std::snprintf(text,sizeof text,"FX DRAW %7.3F",std::min(999.999,p.ms[engine::Particles]));
        else std::snprintf(text,sizeof text,"FX DRAW --");
        line(5,text,0xffeffafa);
        line(6,p.planeWorker?"PLANOS  PAR ON":"PLANOS  PAR OFF",0xff86ffbd);
        std::snprintf(text,sizeof text,"CONFERIDOS %u",p.checkedModels);
        line(7,text,0xffeffafa);
        std::snprintf(text,sizeof text,"DIVIDIDOS  %u",p.splitModels);
        line(8,text,0xffeffafa);
        std::snprintf(text,sizeof text,"TRIANGULOS %u",p.triangles);
        line(9,text,0xffeffafa);
    }
    void profile(const engine::Profile& p,bool ready) {
        count=0;rect(10,10,314,206,0xff101619);
        line(0,"CPU MS    30 FRAMES",0xff86ffbd);
        if (!opt.profiler || !ready) {
            line(1,opt.profiler?"AGUARDE":"USE PROFILER 1",0xffeffafa);return;
        }
        constexpr const char* labels[]={"LISTA","VISAO","STREAM","MUNDO","PART","CENA"};
        char text[64]{};
        for(unsigned i=0;i<engine::Count;++i) {
            if(p.valid&(1u<<i)) std::snprintf(text,sizeof text,"%-8s %.3F",labels[i],p.ms[i]);
            else std::snprintf(text,sizeof text,"%-8s --",labels[i]);
            line(1+i,text,0xffeffafa);
        }
        if (p.valid&512) std::snprintf(text,sizeof text,"OBJ %u DRAW %u",p.objects,p.draws);
        else std::snprintf(text,sizeof text,"OBJ -- DRAW %u",p.draws);
        if (rasterMode) {
            if (p.valid&512) std::snprintf(text,sizeof text,"OBJ %u DRAW --",p.objects);
            else std::snprintf(text,sizeof text,"OBJ -- DRAW --");
        }
        line(7,text,0xff86ffbd);
        std::snprintf(text,sizeof text,"REUSO %u DE %u",p.cached,p.checks);
        line(8,text,0xffeffafa);
        std::snprintf(text,sizeof text,"LOTES %u INST %u",p.groups,p.instances);
        line(9,text,0xffeffafa);
    }
    void build(const Meter& meter,const Info& info,bool full) noexcept {
        count=0;
        rect(10,10,full?314:112,full?126:26,0xff101619);
        char s[64]="FPS --";
        if (meter.fps) std::snprintf(s,sizeof s,"FPS %u",std::min(9999u,meter.fps));
        if (full && meter.fps) std::snprintf(s,sizeof s,"FPS %u   %.2F MS",std::min(meter.fps,9999u),meter.mean);
        line(0,s,0xff86ffbd);
        if (!full) return;
        if (meter.low>0) std::snprintf(s,sizeof s,"1%% LOW %.1F",meter.low);
        else std::memcpy(s,"1% LOW --",sizeof("1% LOW --"));
        line(1,s,0xffeffafa);
        auto number=[](int value,char (&out)[12]){
            if (value<0) std::memcpy(out,"--",3);
            else std::snprintf(out,sizeof out,"%d",value);
        };
        char cpu[12],gpu[12],ram[12];
        number(info.cpu,cpu);number(info.gpu,gpu);number(info.ram,ram);
        std::snprintf(s,sizeof s,"CPU %s%%   GPU %s%%",cpu,gpu);
        line(2,s,0xffeffafa);
        const auto& a=info.activity;
        std::snprintf(s,sizeof s,"RAM %s MB  RW %u KB",ram,a.retained/1024);
        line(3,s,0xffeffafa);
        std::snprintf(s,sizeof s,"RW %d  IMG %d  PAR %d",int(a.pool),int(a.io),int(a.parallel));
        line(4,s,0xff86ffbd);
        std::snprintf(s,sizeof s,"HITS %u   IMG %u",std::min(999999u,a.hits),std::min(999999u,a.reads));
        line(5,s,0xffeffafa);
    }
};
}
