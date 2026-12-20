#pragma once
#include "plugin.hpp"
#include <cfenv>
#include <cstring>

namespace sa::planes {
struct Vertex { int16_t x,y,z; };
struct Triangle { uint16_t a,b,c,material; };
struct Plane { uint8_t data[9],padding; };
struct Data {
    uint16_t spheres,boxes,count,flags;
    void *sphereList,*boxList,*lines;
    const Vertex* vertices;
    const Triangle* triangles;
    Plane* output;
};
static_assert(sizeof(Vertex)==6 && sizeof(Triangle)==8 && sizeof(Plane)==10);
static_assert(offsetof(Data,count)==4 && offsetof(Data,vertices)==20 &&
              offsetof(Data,triangles)==24 && offsetof(Data,output)==28);

constexpr unsigned minimum=1024;
// O executável usa MOVSX para ler a quantidade de triângulos.
inline bool eligibleCount(unsigned n) noexcept {return n>=minimum && n<=INT16_MAX;}
using Calculate=void(__thiscall*)(Plane*,const Vertex*,const Triangle*);
using Allocate=void*(__cdecl*)(unsigned,unsigned);
using Original=void(__thiscall*)(Data*);

struct Slice {
    Calculate calculate;
    const Vertex* vertices;
    const Triangle* triangles;
    Plane* output;
    unsigned begin,end;
    std::fenv_t env;
    bool complete{};

    void run() const {
        for (unsigned i=begin;i<end;++i) calculate(output+i,vertices,triangles+i);
    }
    static void CALLBACK helper(PTP_CALLBACK_INSTANCE,void* context,PTP_WORK) {
        auto& task=*static_cast<Slice*>(context);
        std::fenv_t before{};
        if (std::fegetenv(&before)) return;
        if (!std::fesetenv(&task.env)) {
            task.run();
            task.complete=true;
        }
        std::fesetenv(&before);
    }
};

struct Budget {
    unsigned losses{};
    bool keep(int64_t serial,int64_t parallel) {
        if (serial<=0 || parallel<=0) return false;
        if (parallel<serial) losses=0;
        else ++losses;
        return losses<2;
    }
};
enum class Result { original, verified, split, mismatch, slower };
struct Builder {
    PTP_WORK work{};
    Slice task{};
    unsigned trials{};
    bool disabled{},busy{};
    Budget budget;

    bool open() {
        if (!work) work=CreateThreadpoolWork(Slice::helper,&task,nullptr);
        return work!=nullptr;
    }
    void close() {
        if (work) CloseThreadpoolWork(work);
        work=nullptr;
    }
    using Clock=int64_t(*)();
    Result build(Data* model,Original original,Allocate allocate,Calculate calculate,Clock clock=nullptr) {
        if (!work || disabled || busy || !model || !eligibleCount(model->count) ||
            model->output || !model->vertices || !model->triangles) {
            original(model);
            return Result::original;
        }
        busy=true;
        struct Reset {bool& flag; ~Reset(){flag=false;}} reset{busy};
        const unsigned n=model->count;
        const unsigned mid=(n/2u)&~31u;
        const bool check=trials<3 || trials%32==0;
        // Na conferência, a saída original fica intacta até o fim da comparação.
        Plane* copy=nullptr;
        const bool measure=clock && check && trials>0;
        const auto start=measure?clock():0;
        int64_t middle{};
        if (check) {
            original(model);
            if (measure) middle=clock();
            copy=static_cast<Plane*>(HeapAlloc(GetProcessHeap(),0,n*sizeof(Plane)));
            if (!copy || !model->output) {
                if (copy) HeapFree(GetProcessHeap(),0,copy);
                return Result::original;
            }
        } else {
            // O GTA guarda o elo da lista logo após o último plano.
            copy=static_cast<Plane*>(allocate((n+1)*sizeof(Plane),0));
            if (!copy) {
                original(model);
                return Result::original;
            }
        }
        task={calculate,model->vertices,model->triangles,copy,mid,n,{},false};
        if (!std::fegetenv(&task.env)) {
            SubmitThreadpoolWork(work);
            Slice first{calculate,model->vertices,model->triangles,copy,0,mid,{},false};
            first.run();
            WaitForThreadpoolWorkCallbacks(work,FALSE);
        }
        const auto end=measure?clock():0;
        if (!task.complete) {
            disabled=true;
            if (!check) {
                task.begin=0;
                task.run();
            }
        }
        if (check) {
            for (unsigned i=0;i<n && !disabled;++i)
                disabled=std::memcmp(copy[i].data,model->output[i].data,9)!=0;
            HeapFree(GetProcessHeap(),0,copy);
        } else model->output=copy;
        ++trials;
        if (disabled) return Result::mismatch;
        if (measure && !budget.keep(middle-start,end-middle)) {
            disabled=true;
            return Result::slower;
        }
        return check ? Result::verified : Result::split;
    }
};
}
