#pragma once
#include "measure.hpp"
#include "engine.hpp"
#include <d3dcompiler.h>

namespace sa::objects {
template<class T> void release(T*& p) {if(p) p->Release();p=nullptr;}
using Device=IDirect3DDevice9;
struct Draw {
    DWORD type; INT base; UINT min,vertices,first,count;
    HRESULT draw(Device* d) const {
        return d->DrawIndexedPrimitive(D3DPRIMITIVETYPE(type),base,min,vertices,first,count);
    }
};
struct Key {
    Draw call;
    D3DMATRIX view,projection;
    D3DVIEWPORT9 viewport;
    UINT offset,stride;
    IDirect3DVertexBuffer9* vb;
    IDirect3DIndexBuffer9* ib;
    IDirect3DVertexDeclaration9* layout;
    IDirect3DBaseTexture9* texture;
    DWORD states[32],stage[16],sampler[14];
    bool capture(Device* d,Draw args,D3DMATRIX& world) {
        call=args;
        if (args.type!=D3DPT_TRIANGLELIST && args.type!=D3DPT_TRIANGLESTRIP) return false;
        for(auto item:{D3DRS_ALPHABLENDENABLE,D3DRS_ALPHATESTENABLE,D3DRS_LIGHTING,
                D3DRS_STENCILENABLE,D3DRS_CLIPPLANEENABLE,D3DRS_VERTEXBLEND,
                D3DRS_INDEXEDVERTEXBLENDENABLE,D3DRS_SPECULARENABLE,D3DRS_RANGEFOGENABLE}) {
            DWORD v{};
            if (FAILED(d->GetRenderState(item,&v)) || v) return false;
        }
        DWORD v{};
        if (FAILED(d->GetRenderState(D3DRS_ZWRITEENABLE,&v)) || !v ||
            FAILED(d->GetRenderState(D3DRS_ZENABLE,&v)) || v!=D3DZB_TRUE ||
            FAILED(d->GetTextureStageState(1,D3DTSS_COLOROP,&v)) || v!=D3DTOP_DISABLE ||
            FAILED(d->GetTextureStageState(0,D3DTSS_TEXTURETRANSFORMFLAGS,&v)) || v ||
            FAILED(d->GetTextureStageState(0,D3DTSS_TEXCOORDINDEX,&v)) || v) return false;
        UINT freq{};
        if (FAILED(d->GetStreamSourceFreq(0,&freq)) || freq!=1 ||
            FAILED(d->GetStreamSourceFreq(1,&freq)) || freq!=1) return false;
        IDirect3DVertexShader9* vs{};IDirect3DPixelShader9* ps{};
        if (FAILED(d->GetVertexShader(&vs)) || vs) {release(vs);return false;}
        if (FAILED(d->GetPixelShader(&ps)) || ps) {release(ps);return false;}
        unsigned n=0;
        for(auto item:{D3DRS_FOGENABLE,D3DRS_FOGTABLEMODE,D3DRS_FOGCOLOR,D3DRS_FOGSTART,
            D3DRS_FOGEND,D3DRS_FOGDENSITY,D3DRS_FOGVERTEXMODE,D3DRS_COLORWRITEENABLE,
            D3DRS_FILLMODE,D3DRS_CULLMODE,D3DRS_ZFUNC,D3DRS_SLOPESCALEDEPTHBIAS,
            D3DRS_DEPTHBIAS,D3DRS_TEXTUREFACTOR,D3DRS_SHADEMODE,D3DRS_SRGBWRITEENABLE,
            D3DRS_SCISSORTESTENABLE,D3DRS_WRAP0,D3DRS_CLIPPING,D3DRS_MULTISAMPLEMASK})
            if(FAILED(d->GetRenderState(item,&states[n++]))) return false;
        if ((states[0] && !states[1]) || states[16] || !states[18]) return false;
        n=0;
        for(auto item:{D3DTSS_COLOROP,D3DTSS_COLORARG1,D3DTSS_COLORARG2,D3DTSS_ALPHAOP,
                D3DTSS_ALPHAARG1,D3DTSS_ALPHAARG2,D3DTSS_COLORARG0,D3DTSS_ALPHAARG0,
                D3DTSS_RESULTARG,D3DTSS_CONSTANT})
            if(FAILED(d->GetTextureStageState(0,item,&stage[n++]))) return false;
        for(unsigned i=1;i<=11;++i)
            if(FAILED(d->GetSamplerState(0,D3DSAMPLERSTATETYPE(i),&sampler[i]))) return false;
        if (FAILED(d->GetTransform(D3DTS_VIEW,&view)) || FAILED(d->GetTransform(D3DTS_PROJECTION,&projection)) ||
            FAILED(d->GetTransform(D3DTS_WORLD,&world)) || FAILED(d->GetViewport(&viewport))) return false;
        // O bloco de estado do primeiro desenho mantém as referências até a emissão.
        bool ok=SUCCEEDED(d->GetStreamSource(0,&vb,&offset,&stride)) && vb &&
            SUCCEEDED(d->GetIndices(&ib)) && ib && SUCCEEDED(d->GetVertexDeclaration(&layout)) && layout &&
            SUCCEEDED(d->GetTexture(0,&texture));
        if(vb) vb->Release();
        if(ib) ib->Release();
        if(layout) layout->Release();
        if(texture) texture->Release();
        return ok;
    }
};
struct Batch {
    static constexpr unsigned capacity=32;
    Key key{};
    D3DMATRIX worlds[capacity]{};
    IDirect3DStateBlock9* original{};
    unsigned count{};
    DWORD shader[1024]{};
    bool compiled{},broken{};
    void init() {
        // A saída fixa de cor/UV do VS 2.0 preserva o pixel pipeline fixo.
        // O hardware ainda deve oferecer as frequências de stream de VS 3.0.
        constexpr char source[]=R"(
            row_major float4x4 view : register(c0);
            row_major float4x4 proj : register(c4);
            void main(float3 pos:POSITION0, float4 color:COLOR0, float2 uv:TEXCOORD0,
                      float4 x:TEXCOORD1,float4 y:TEXCOORD2,float4 z:TEXCOORD3,float4 w:TEXCOORD4,
                      out float4 clip:POSITION0,out float4 tint:COLOR0,out float2 tex:TEXCOORD0) {
                clip=mul(mul(pos.x*x+pos.y*y+pos.z*z+w,view),proj);
                tint=color; tex=uv;
            })";
        auto dll=LoadLibraryExW(L"d3dcompiler_47.dll",nullptr,LOAD_LIBRARY_SEARCH_SYSTEM32);
        if (!dll) return;
        auto fn=reinterpret_cast<decltype(&D3DCompile)>(GetProcAddress(dll,"D3DCompile"));
        ID3DBlob *out{},*err{};
        if (fn && SUCCEEDED(fn(source,sizeof source-1,nullptr,nullptr,nullptr,"main","vs_2_0",
            D3DCOMPILE_OPTIMIZATION_LEVEL3,0,&out,&err)) && out && out->GetBufferSize()<=sizeof shader) {
            std::memcpy(shader,out->GetBufferPointer(),out->GetBufferSize());compiled=true;
        }
        release(err);release(out);FreeLibrary(dll);
    }
    bool instances(Device* d) {
        D3DCAPS9 caps{};
        if (!compiled || FAILED(d->GetDeviceCaps(&caps)) || caps.VertexShaderVersion<D3DVS_VERSION(3,0) ||
            caps.MaxStreams<2 || d->GetSoftwareVertexProcessing()) return false;
        D3DVERTEXELEMENT9 desc[MAXD3DDECLLENGTH+1]{};
        UINT n=0;
        if (FAILED(key.layout->GetDeclaration(desc,&n)) || n<4 || n>6) return false;
        unsigned flags=0;
        for(unsigned i=0;i<n-1;++i) {
            auto& e=desc[i];
            if(e.Stream || e.UsageIndex || e.Method) return false;
            if(e.Usage==D3DDECLUSAGE_POSITION && e.Type==D3DDECLTYPE_FLOAT3) flags|=1;
            else if(e.Usage==D3DDECLUSAGE_COLOR && e.Type==D3DDECLTYPE_D3DCOLOR) flags|=2;
            else if(e.Usage==D3DDECLUSAGE_TEXCOORD && e.Type==D3DDECLTYPE_FLOAT2) flags|=4;
            else if(e.Usage!=D3DDECLUSAGE_NORMAL) return false;
        }
        if (flags!=7) return false;
        --n;
        for(unsigned i=0;i<4;++i)
            desc[n++]={1,WORD(i*16),D3DDECLTYPE_FLOAT4,0,D3DDECLUSAGE_TEXCOORD,BYTE(i+1)};
        desc[n]=D3DDECL_END();
        IDirect3DVertexDeclaration9* layout{};
        IDirect3DVertexShader9* vs{};
        IDirect3DVertexBuffer9* matrices{};
        void* ptr{};
        bool ok=SUCCEEDED(d->CreateVertexDeclaration(desc,&layout)) &&
            SUCCEEDED(d->CreateVertexShader(shader,&vs)) &&
            SUCCEEDED(d->CreateVertexBuffer(count*sizeof(D3DMATRIX),D3DUSAGE_WRITEONLY,0,
                D3DPOOL_DEFAULT,&matrices,nullptr)) &&
            SUCCEEDED(matrices->Lock(0,0,&ptr,0));
        if(ok) {
            std::memcpy(ptr,worlds,count*sizeof(D3DMATRIX));
            ok=SUCCEEDED(matrices->Unlock()) && SUCCEEDED(d->SetVertexDeclaration(layout)) &&
                SUCCEEDED(d->SetVertexShader(vs)) && SUCCEEDED(d->SetVertexShaderConstantF(0,&key.view._11,4)) &&
                SUCCEEDED(d->SetVertexShaderConstantF(4,&key.projection._11,4)) &&
                SUCCEEDED(d->SetStreamSource(1,matrices,0,sizeof(D3DMATRIX))) &&
                SUCCEEDED(d->SetStreamSourceFreq(0,D3DSTREAMSOURCE_INDEXEDDATA|count)) &&
                SUCCEEDED(d->SetStreamSourceFreq(1,UINT(D3DSTREAMSOURCE_INSTANCEDATA)|1)) &&
                SUCCEEDED(key.call.draw(d));
            auto a=d->SetStreamSourceFreq(0,1),b=d->SetStreamSourceFreq(1,1);
            auto c=original->Apply();
            if (FAILED(a)||FAILED(b)||FAILED(c)) broken=true;
        }
        release(layout);release(vs);release(matrices);
        return ok;
    }
    // Chamar antes de trocar de geometria, câmera ou estado. Nenhum recurso sobrevive à lista.
    void flush(Device* d) {
        if(!count) return;
        engine::drawing=true;
        IDirect3DStateBlock9* restore{};
        bool saved=SUCCEEDED(d->CreateStateBlock(D3DSBT_ALL,&restore)) && restore;
        if(!saved) broken=true;
        if(FAILED(original->Apply())) broken=true;
        if(count>1) ++measure::groups;
        bool gpu=count>1 && opt.gpu && !broken;
        if(gpu && instances(d)) measure::instances+=count;
        else {
            if(gpu) ++measure::rejected;
            for(unsigned i=0;i<count;++i) {
                d->SetTransform(D3DTS_WORLD,&worlds[i]);
                key.call.draw(d);
            }
        }
        if(saved && FAILED(restore->Apply())) broken=true;
        release(restore);release(original);count=0;
        engine::drawing=false;
    }
    bool append(Device* d,Draw call,bool more) {
        Key k{};D3DMATRIX world{};
        if(broken || !k.capture(d,call,world)) {flush(d);return false;}
        if(count && std::memcmp(&k,&key,sizeof k)) flush(d);
        if(broken || (!count && !more)) return false;
        if(!count) {
            if(FAILED(d->CreateStateBlock(D3DSBT_ALL,&original)) || !original) return false;
            key=k;
        }
        worlds[count++]=world;
        if(!more || count==capacity) flush(d);
        return true;
    }
};
}
