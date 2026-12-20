#include "sprites.hpp"
#include <d3dcompiler.h>
#include <cstring>

namespace sa::engine {
namespace {
using namespace sprites;
using State=int(__cdecl*)(int,void*);
using Plain=int(__cdecl*)(int,Vertex*,int);
using Indexed=int(__cdecl*)(int,Vertex*,int,uint16_t*,int);
using Line=int(__cdecl*)(Vertex*,int,int,int);
using Triangle=int(__cdecl*)(Vertex*,int,int,int,int);
static State set{};
static Plain single{};
static Indexed indexed{};
static Line line{};
static Triangle triangle{};
static DWORD thread{};
static IDirect3DDevice9* device{};
static thread_local bool capturing{};
static Buffer buffer;
static IDirect3DVertexDeclaration9* declaration{};
static IDirect3DVertexShader9* vs{};
static IDirect3DVertexBuffer9 *corners{},*data{};
static IDirect3DIndexBuffer9* indices{};
static DWORD code[2048]{};
static bool compiled{},rejected{};
static std::atomic_bool broken{};
static bool here() {return capturing && GetCurrentThreadId()==thread;}
template<class T> void release(T*& ptr) {if(ptr) {ptr->Release();ptr=nullptr;}}
template<class T> bool fill(T* b,const void* source,unsigned size,DWORD flags) {
    void* dest{};
    if (FAILED(b->Lock(0,size,&dest,flags))) return false;
    std::memcpy(dest,source,size);
    return SUCCEEDED(b->Unlock());
}
static bool createBuffers() {
    D3DCAPS9 caps{};
    if (!compiled || FAILED(device->GetDeviceCaps(&caps)) || caps.VertexShaderVersion<D3DVS_VERSION(3,0) ||
        !(caps.DevCaps&D3DDEVCAPS_HWTRANSFORMANDLIGHT) || caps.MaxStreams<2 ||
        device->GetSoftwareVertexProcessing()) return false;
    const D3DVERTEXELEMENT9 desc[]={
        {0,0,D3DDECLTYPE_FLOAT4,0,D3DDECLUSAGE_POSITION,0},
        {1,0,D3DDECLTYPE_FLOAT4,0,D3DDECLUSAGE_TEXCOORD,0},
        {1,16,D3DDECLTYPE_FLOAT4,0,D3DDECLUSAGE_TEXCOORD,1},
        {1,32,D3DDECLTYPE_FLOAT4,0,D3DDECLUSAGE_TEXCOORD,2},
        {1,48,D3DDECLTYPE_FLOAT4,0,D3DDECLUSAGE_TEXCOORD,3},
        {1,64,D3DDECLTYPE_FLOAT2,0,D3DDECLUSAGE_TEXCOORD,4},
        {1,72,D3DDECLTYPE_D3DCOLOR,0,D3DDECLUSAGE_COLOR,0},D3DDECL_END()
    };
    constexpr float basis[16]={1,0,0,0, 0,1,0,0, 0,0,1,0, 0,0,0,1};
    constexpr uint16_t order[]={0,1,2,0,2,3};
    return SUCCEEDED(device->CreateVertexDeclaration(desc,&declaration)) &&
        SUCCEEDED(device->CreateVertexShader(code,&vs)) &&
        SUCCEEDED(device->CreateVertexBuffer(sizeof basis,D3DUSAGE_WRITEONLY,0,D3DPOOL_DEFAULT,&corners,nullptr)) &&
        SUCCEEDED(device->CreateIndexBuffer(sizeof order,D3DUSAGE_WRITEONLY,D3DFMT_INDEX16,D3DPOOL_DEFAULT,&indices,nullptr)) &&
        SUCCEEDED(device->CreateVertexBuffer(sizeof(Instance)*limit,D3DUSAGE_WRITEONLY|D3DUSAGE_DYNAMIC,0,
            D3DPOOL_DEFAULT,&data,nullptr)) &&
        fill(corners,basis,sizeof basis,0) && fill(indices,order,sizeof order,0);
}
static bool instanceDraw(unsigned first,unsigned n) {
    if (rejected || !compiled || n<16) return false;
    auto d=device;
    D3DVIEWPORT9 view{};
    DWORD fog{},tex{},clip{};
    UINT freq0{},freq1{};
    if (FAILED(d->GetViewport(&view)) || !view.Width || !view.Height || view.MinZ!=0 || view.MaxZ!=1 ||
        FAILED(d->GetRenderState(D3DRS_FOGENABLE,&fog)) || fog ||
        FAILED(d->GetRenderState(D3DRS_CLIPPLANEENABLE,&clip)) || clip ||
        FAILED(d->GetTextureStageState(0,D3DTSS_TEXTURETRANSFORMFLAGS,&tex)) || tex ||
        FAILED(d->GetStreamSourceFreq(0,&freq0)) || freq0!=1 ||
        FAILED(d->GetStreamSourceFreq(1,&freq1)) || freq1!=1) return false;
    IDirect3DVertexShader9* oldVS{};
    IDirect3DPixelShader9* oldPS{};
    if (FAILED(d->GetVertexShader(&oldVS)) || oldVS) {release(oldVS);return false;}
    if (FAILED(d->GetPixelShader(&oldPS)) || oldPS) {release(oldPS);return false;}
    static Instance packed[limit];
    for(unsigned i=0;i<n;++i) if(!pack(buffer.vertices+(first+i)*4,packed[i])) return false;
    if (!vs && !createBuffers()) {spriteReset();rejected=true;return false;}
    if (!fill(data,packed,n*sizeof(Instance),D3DLOCK_DISCARD)) return false;
    IDirect3DStateBlock9* saved{};
    if (FAILED(d->CreateStateBlock(D3DSBT_ALL,&saved)) || !saved) return false;
    const float transform[]={2.f/view.Width,-2.f/view.Height,
        -1.f-2.f*view.X/view.Width,1.f+2.f*view.Y/view.Height};
    drawing=true;
    bool ok=SUCCEEDED(d->SetVertexDeclaration(declaration)) &&
        SUCCEEDED(d->SetVertexShader(vs)) && SUCCEEDED(d->SetVertexShaderConstantF(0,transform,1)) &&
        SUCCEEDED(d->SetIndices(indices)) && SUCCEEDED(d->SetStreamSource(0,corners,0,16)) &&
        SUCCEEDED(d->SetStreamSource(1,data,0,sizeof(Instance))) &&
        SUCCEEDED(d->SetStreamSourceFreq(0,D3DSTREAMSOURCE_INDEXEDDATA|n)) &&
        SUCCEEDED(d->SetStreamSourceFreq(1,UINT(D3DSTREAMSOURCE_INSTANCEDATA)|1u)) &&
        SUCCEEDED(d->DrawIndexedPrimitive(D3DPT_TRIANGLELIST,0,0,4,0,2));
    const auto a=d->SetStreamSourceFreq(0,1),b=d->SetStreamSourceFreq(1,1);
    auto hr=saved->Apply();
    saved->Release();
    drawing=false;
    if (FAILED(a) || FAILED(b) || FAILED(hr)) broken=true;
    if (ok) instanceCount+=n;else rejected=true;
    return ok;
}
static void send() {
    const unsigned count=buffer.used;
    if (!count) return;
    buffer.used=0;
    if (count==1) {single(5,buffer.vertices,4);return;}
    unsigned offset=0;
    // A primeira chamada normal aplica os estados pendentes do RenderWare.
    if (count>=17 && opt.instances && compiled && !rejected && !broken) {
        if (single(5,buffer.vertices,4)) {
            if (instanceDraw(1,count-1)) {++groupCount;return;}
            offset=1;
        }
    }
    auto n=count-offset;
    auto v=buffer.vertices+offset*4;
    if(indexed(3,v,int(4*n),buffer.indices,int(6*n))) ++groupCount;
    else for(unsigned i=0;i<n;++i) single(5,v+i*4,4);
}
static int __cdecl change(int key,void* value) {
    if (here() && buffer.changed(key,uintptr_t(value))) send();
    auto ok=set(key,value);
    if (here() && !ok) buffer.invalidate();
    return ok;
}
static int __cdecl quad(int type,Vertex* v,int count) {
    if (!here()) return single(type,v,count);
    if (type!=5 || count!=4 || !v || !buffer.textured() || broken) {
        send();return single(type,v,count);
    }
    if (buffer.used==limit) send();
    buffer.add(v);return 1;
}
static int __cdecl other(int type,Vertex* v,int n,uint16_t* p,int count) {
    if (here()) send();
    return indexed(type,v,n,p,count);
}
static int __cdecl linePass(Vertex* v,int n,int a,int b) {
    if (here()) send();
    return line(v,n,a,b);
}
static int __cdecl triPass(Vertex* v,int n,int a,int b,int c) {
    if (here()) send();
    return triangle(v,n,a,b,c);
}
}
#ifdef SA_BATCH_TEST
bool verifySpriteSequence() {
    static unsigned singles{},draws{},vertices{},order{};
    singles=draws=vertices=order=0;
    single=[](int,Vertex* v,int)->int {if (unsigned(v->x)!=order++) return 0;++singles;return 1;};
    indexed=[](int kind,Vertex* v,int n,uint16_t* ix,int count)->int {
        if (kind!=3 || count!=6*n/4 || n%4 || ix[count-1]!=n-1) return 0;
        for(int i=0;i<n;i+=4) if (unsigned(v[i].x)!=order++) return 0;
        ++draws;vertices+=n;return 1;
    };
    set=[](int,void*)->int {return 1;};
    capturing=true;thread=GetCurrentThreadId();buffer.invalidate();
    Vertex v[4]{};
    for(unsigned i=0;i<140;++i) {
        change(1,reinterpret_cast<void*>(uintptr_t(i<130?1:2)));
        change(6,reinterpret_cast<void*>(uintptr_t(i<139)));
        v[0].x=float(i);quad(5,v,4);
    }
    send();capturing=false;
    return order==140 && draws==3 && vertices==139*4 && singles==1 && !buffer.used;
}
#endif
void spriteInit() {
    auto dll=LoadLibraryExW(L"d3dcompiler_47.dll",nullptr,LOAD_LIBRARY_SEARCH_SYSTEM32);
    if (!dll) {log("Sem compilador do Windows. Instancing desativado.");return;}
    auto compile=reinterpret_cast<decltype(&D3DCompile)>(GetProcAddress(dll,"D3DCompile"));
    ID3DBlob *out{},*err{};
    if (compile && SUCCEEDED(compile(shader,sizeof(shader)-1,nullptr,nullptr,nullptr,"main","vs_3_0",
        D3DCOMPILE_OPTIMIZATION_LEVEL3,0,&out,&err)) && out && out->GetBufferSize()<=sizeof code) {
        std::memcpy(code,out->GetBufferPointer(),out->GetBufferSize());
        compiled=true;
    }
    release(err);release(out);FreeLibrary(dll);
    log("Shader para luzes compilado=%d",int(compiled));
}
void spriteReset() {
    release(declaration);release(vs);release(data);release(corners);release(indices);
    rejected=false;
}
void spritePass(void(__cdecl* original)(),IDirect3DDevice9* d) {
    uintptr_t root{};
    if (capturing || broken || !d || !read(reinterpret_cast<void*>(0xC97B24),root) ||
        root<65536 || root>0xfffff000 || (root&3)) {original();return;}
    auto table=reinterpret_cast<void**>(root+16);
    constexpr unsigned slots[]={4,6,7,8,9};
    void* replacement[]={(void*)&change,(void*)&linePass,(void*)&triPass,(void*)&quad,(void*)&other};
    void* old[10]{};
    MEMORY_BASIC_INFORMATION m{};
    if (!VirtualQuery(table,&m,sizeof m) || m.Protect!=PAGE_READWRITE ||
        uintptr_t(table)+sizeof old>uintptr_t(m.BaseAddress)+m.RegionSize || !read(table,old)) {
        original();return;
    }
    for(auto i:slots) {
        if (!VirtualQuery(old[i],&m,sizeof m) || m.AllocationBase!=GetModuleHandleW(nullptr) ||
            !(m.Protect&(PAGE_EXECUTE_READ|PAGE_EXECUTE_WRITECOPY|PAGE_EXECUTE_READWRITE))) {original();return;}
    }
    set=reinterpret_cast<State>(old[4]);line=reinterpret_cast<Line>(old[6]);
    triangle=reinterpret_cast<Triangle>(old[7]);single=reinterpret_cast<Plain>(old[8]);
    indexed=reinterpret_cast<Indexed>(old[9]);
    unsigned n=0;
    for (;n<std::size(slots);++n) {
        unsigned k=slots[n];
        if (InterlockedCompareExchangePointer(table+k,replacement[n],old[k])!=old[k]) break;
    }
    if (n==std::size(slots)) {
        thread=GetCurrentThreadId();device=d;
        buffer.invalidate();capturing=true;
        original();send();
        capturing=false;
    }
    const bool incomplete=n!=std::size(slots);
    while(n) {
        --n;auto k=slots[n];
        if (InterlockedCompareExchangePointer(table+k,old[k],replacement[n])!=replacement[n]) broken=true;
    }
    if (incomplete) original();
}
}
