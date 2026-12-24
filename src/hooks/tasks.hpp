#pragma once
#include "measure.hpp"
#include "spatial.hpp"
#include "planes.hpp"

namespace sa::tasks {
struct Scheduler {
    PTP_POOL pool{};
    TP_CALLBACK_ENVIRON env{};
    unsigned limit{};
    bool open(unsigned requested) {
        DWORD_PTR mask{},system{};
        if (!GetProcessAffinityMask(GetCurrentProcess(),&mask,&system)) return false;
        unsigned cpu=std::popcount(mask);
        if(cpu<2 || pool) return false;
        pool=CreateThreadpool(nullptr);
        if (!pool) return false;
        limit=std::min(cpu-1,requested?std::min(8u,requested):3u);
        SetThreadpoolThreadMaximum(pool,limit);
        InitializeThreadpoolEnvironment(&env);
        SetThreadpoolCallbackPool(&env,pool);
        measure::workers=limit;
        return true;
    }
    void close() {
        if(pool) {CloseThreadpool(pool);DestroyThreadpoolEnvironment(&env);pool=nullptr;}
        measure::workers=limit=0;
    }
    template<class Fn> struct Part {
        Fn* fn{};
        unsigned lo{},hi{};
        PTP_WORK work{};
        static void CALLBACK process(PTP_CALLBACK_INSTANCE,void* data,PTP_WORK) {
            auto& p=*static_cast<Part*>(data);
            (*p.fn)(p.lo,p.hi);
        }
    };
    // Todas as faixas terminam antes da devolução do snapshot ao produtor.
    template<class Fn> void run(unsigned n,unsigned grain,Fn fn) {
        const unsigned k=std::min(limit+1,std::max(1u,n/grain));
        if(k<=1) {fn(0,n);return;}
        Part<Fn> parts[8]{};
        bool split=false;
        for(unsigned i=1;i<k;++i) {
            auto& part=parts[i-1];
            part={&fn,n*i/k,n*(i+1)/k};
            part.work=CreateThreadpoolWork(&Part<Fn>::process,&part,&env);
            if (part.work) {SubmitThreadpoolWork(part.work);split=true;}
            else fn(part.lo,part.hi);
        }
        fn(0,n/k);
        for(auto& p:parts) if (p.work) {
            WaitForThreadpoolWorkCallbacks(p.work,FALSE);CloseThreadpoolWork(p.work);
        }
        if (split) ++measure::splits;
    }
};
inline Scheduler scheduler;
struct Visibility {
    std::array<spatial::Entry,4096> results{};
    void run(spatial::Job& j,spatial::Kernel kernel) {
        scheduler.run((j.count+7)/8,32,[&](unsigned a,unsigned b) {
            spatial::Tile tile{};
            for(unsigned i=a*8;i<b*8;i+=8) {
                unsigned n=std::min(j.count-i,8u);
                for(unsigned k=0;k<n;++k) tile.set(k,j.spheres[i+k]);
                kernel(j.camera,tile);
                for(unsigned k=0;k<n;++k) results[i+k]={j.spheres[i+k],tile.margin[k],tile.distance[k]};
            }
        });
        j.table.reset();
        for(unsigned i=0;i<j.count;++i) j.table.put(results[i]);
    }
};
struct BroadPhase {
    planes::Data source{};
    spatial::Sphere sphere{};
    std::array<planes::Plane,32767> snapshot{};
    std::array<BYTE,32767> reject{};
    unsigned verified{};
    bool valid{},broken{};
    static bool outside(const planes::Plane& plane,spatial::Sphere s) {
        int16_t c[4];std::memcpy(c,plane.data,sizeof c);
        const auto p=s.center;
        const float x=p.x*c[0],y=p.y*c[1],z=p.z*c[2],d=float(c[3])*32;
        const float margin=.01f+(std::abs(x)+std::abs(y)+std::abs(z)+std::abs(d))*1.e-9f;
        return std::abs(((x+z)+y-d)/4096.f)>s.r+margin;
    }
    bool start(spatial::Sphere s) {
        auto n=source.count;
        if (broken || n<512 || n>snapshot.size() || !source.output || !s.center.valid() ||
            !(s.r>=0 && s.r<10000) || !readAt(source.output,snapshot.data(),sizeof(snapshot[0])*n)) return false;
        sphere=s;
        scheduler.run(n,256,[this](unsigned a,unsigned b) {
            for(unsigned i=a;i<b;++i) reject[i]=outside(snapshot[i],sphere);
        });
        return true;
    }
    bool skip(unsigned i,const planes::Plane* p,spatial::Sphere s) const {
        return valid && i<source.count && reject[i] && s==sphere &&
            p==source.output+i && !std::memcmp(p,snapshot.data()+i,8);
    }
};
struct Vertex { spatial::Point p;BYTE attributes[24]; };
static_assert(sizeof(Vertex)==36);
struct FxBatch {
    static constexpr unsigned max=2046;
    std::array<Vertex,max> vertices{};
    std::array<BYTE,max/3> keep{};
    static bool visible(const Vertex* v,const spatial::Camera& c) {
        for(auto& plane:c.p) {
            auto outside=[&](spatial::Point p){
                return p.x*plane.x+p.y*plane.y+p.z*plane.z+plane.w>1.f;
            };
            if(outside(v[0].p) && outside(v[1].p) && outside(v[2].p)) return false;
        }
        return true;
    }
    unsigned filter(unsigned n,spatial::Camera c) {
        scheduler.run(n/3,64,[&](unsigned a,unsigned b) {
            for(unsigned i=a;i<b;++i) keep[i]=visible(vertices.data()+i*3,c);
        });
        unsigned count=0;
        for(unsigned i=0;i<n;i+=3) if (keep[i/3]) {
            if(count!=i) std::memcpy(vertices.data()+count,vertices.data()+i,3*sizeof(Vertex));
            count+=3;
        }
        return count;
    }
};
}
