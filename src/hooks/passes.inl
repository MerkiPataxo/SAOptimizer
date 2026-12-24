// Incluído em engine.cpp. Somente a thread dona acessa entidades, RenderWare e D3D9.
using scene::Pose;
using scene::Decision;
using scene::Bounds;
static unsigned hashPtr(void* p) {return (uintptr_t(p)*2654435761u)>>20;}
struct Center {Pose key;Point local,world;};
static Center centers[4096]{};
static void __fastcall transformPoint(void* self,void*,Point* out,const Point* local) {
    using Fn=void(__thiscall*)(void*,Point*,const Point*);
    auto original=reinterpret_cast<Fn>(0x5334F0);
    if(!mainThread() || !scanning || !self || !local || !out) {original(self,out,local);return;}
    Pose key{};key.load(self);
    auto& slot=centers[hashPtr(self)];
    if(slot.key==key && !std::memcmp(local,&slot.local,sizeof(Point))) {
        *out=slot.world;++measure::transformed;return;
    }
    original(self,out,local);
    slot={key,*local,*out};
}
// Reaproveitar entre varreduras apenas com câmera e limites do modelo idênticos.
// Para oclusão, a projeção e todo o conjunto ativo também precisam coincidir.
struct Occluders {
    std::array<BYTE,0xAC*28> active{};
    std::array<BYTE,64> transform{};
    DWORD width{},height{},fov{},count{};
    bool operator==(const Occluders&) const=default;
};
static unsigned listGeneration{},occlusionGeneration{};
static void cacheView() {
    DWORD a{},b{};
    if(!get(0x53454D,a) || !get(0x53456B,b) || a!=0xA9B0C8 || b!=a) {
        cameraOk=false;return;
    }
    static View last{};
    static Occluders old{};
    const bool changed=std::memcmp(&last,&view,sizeof view)!=0;
    if(changed) {++listGeneration;last=view;}
    if (!opt.occlusion) return;
    Occluders current{};
    if(!get(0xC73CC0,current.count) || current.count>28 ||
       !get(0xB6FA2C,current.transform) || !get(0xC17044,current.width) ||
       !get(0xC17048,current.height) || !get(0x8D5038,current.fov) ||
       (current.count && !readAt(reinterpret_cast<void*>(0xC78610),current.active.data(),current.count*0xAC))) {
        cameraOk=false;return;
    }
    if (changed || current!=old) {++occlusionGeneration;old=current;}
}
static Decision visibleList[4096]{},occludedList[4096]{};
static unsigned epoch{};
template<bool Occlusion> static bool __fastcall decide(void* self,void*) {
    using Fn=bool(__thiscall*)(void*);
    auto real=reinterpret_cast<Fn>(Occlusion?0x71FAE0:0x534540);
    if(!mainThread() || !scanning || !cameraOk || !self ||
       (*reinterpret_cast<BYTE*>(uintptr_t(self)+0x36)&7)!=1 || !sameCamera()) return real(self);
    unsigned active=Occlusion?*reinterpret_cast<unsigned*>(0xC73CC0):0;
    if(Occlusion && !active) {++measure::hidden;return false;}
    auto& slot=(Occlusion?occludedList:visibleList)[hashPtr(self)];
    Pose key{};key.load(self);
    if(key.model>=20000) return real(self);
    const auto model=reinterpret_cast<DWORD*>(0xA9B0C8)[key.model];
    if(!model) return real(self);
    auto col=*reinterpret_cast<const DWORD*>(model+0x14);
    if(!col) return real(self);
    Bounds bounds{};
    std::memcpy(bounds.bytes.data(),reinterpret_cast<void*>(col),bounds.bytes.size());
    unsigned generation=Occlusion?occlusionGeneration:listGeneration;
    if (slot.matches(generation,active,key,bounds)) {
        if (Occlusion) ++measure::hidden;else ++measure::listed;
        return slot.answer;
    }
    bool answer=real(self);
    slot={key,bounds,generation,active,answer};
    return answer;
}
static tasks::BroadPhase broad;
static void __cdecl attachPlanes(planes::Data* data) {
    reinterpret_cast<void(__cdecl*)(planes::Data*)>(0x416330)(data);
    if(!mainThread()) return;
    broad.valid=false;
    broad.source=data?*data:planes::Data{};
}
static bool __cdecl testTriangle(const Sphere* sphere,const planes::Vertex* v,
        const planes::Triangle* tri,const planes::Plane* plane) {
    auto original=reinterpret_cast<decltype(&testTriangle)>(0x4165B0);
    if (!mainThread() || !sphere || !plane || !tri || broad.broken ||
        v!=broad.source.vertices || broad.source.count<512) return original(sphere,v,tri,plane);
    auto& cost=measure::costs[measure::Collision];
    unsigned i=(uintptr_t(tri)-uintptr_t(broad.source.triangles))/sizeof(*tri);
    if (!i) {
        broad.valid=false;
        if(plane==broad.source.output && cost.allowed(GetTickCount64())) {
            auto t=now();
            broad.valid=broad.start(*sphere);
            unsigned saved=broad.valid?unsigned(std::count(broad.reject.begin(),broad.reject.begin()+broad.source.count,BYTE(1))):0;
            // Se preparar as rejeições já exceder 10 ns por plano descartado, voltar à engine.
            if(measure::elapsed(t,now(),hz)*100>saved) saved=0;
            cost.charge(measure::elapsed(t,now(),hz),saved,GetTickCount64());
        }
    }
    if (!broad.skip(i,plane,*sphere)) return original(sphere,v,tri,plane);
    if (++broad.verified<=1024 || !(broad.verified&127)) {
        bool hit=original(sphere,v,tri,plane);
        if (hit) {broad.broken=true;failures.fetch_or(32);}
        return hit;
    }
    ++measure::avoided;
    return false;
}
static tasks::FxBatch fxBatch;
static void* __cdecl transformFx(void* vertices,unsigned n,void* matrix,unsigned flags) {
    auto original=reinterpret_cast<decltype(&transformFx)>(0x7EF450);
    auto& cost=measure::costs[measure::Particles];
    View current{};
    if (!mainThread() || matrix || uintptr_t(vertices)!=0xC4D958 || n<384 ||
        n>fxBatch.max || n%3 || !cost.allowed(GetTickCount64()) || !getView(current))
        return original(vertices,n,matrix,flags);
    auto t=now();
    std::memcpy(fxBatch.vertices.data(),vertices,n*sizeof(tasks::Vertex));
    auto m=fxBatch.filter(n,spatial::planes(current));
    measure::culled+=(n-m)/3;
    cost.charge(measure::elapsed(t,now(),hz),(n-m)/3,GetTickCount64());
    if(!m) return nullptr;
    return original(m==n?vertices:fxBatch.vertices.data(),m,matrix,flags);
}

static objects::Batch lod;
static scene::List lodList;
static bool objectReady{},inList{},captureDraw{},moreDraws{};
static unsigned currentLod{},submittedDraws{};
static DWORD geometry(DWORD e) {
    BYTE type{},kind{};DWORD atomic{},geo{},mesh{};unsigned short count{};
    if(e<65536 || !get(e+0x36,type) || (type&7)!=1 || !get(e+0x18,atomic) || !atomic ||
        !get(atomic,kind) || kind!=1 || !get(atomic+0x18,geo) || !geo ||
        !get(geo+0x54,mesh) || !mesh || !get(mesh+4,count) || count!=1) return 0;
    return geo;
}
static void __cdecl renderList() {
    auto real=reinterpret_cast<Routine>(0x553AA0);
    if(!mainThread() || !objectReady || inList || !device || lod.broken ||
        *reinterpret_cast<IDirect3DDevice9**>(deviceSlot)!=device ||
        !measure::costs[measure::Objects].allowed(GetTickCount64())) {real();return;}
    inList=true;currentLod=0;lodList.count=0;
    real();
    lod.flush(device);
    inList=false;
}
static void __cdecl renderLod(void* entity) {
    using Fn=void(__cdecl*)(void*);
    auto real=reinterpret_cast<Fn>(0x553260);
    if(!mainThread() || !inList || captureDraw) {real(entity);return;}
    const unsigned i=currentLod++;
    unsigned count=*reinterpret_cast<unsigned*>(0xB76840);
    if(!i) {
        scene::Loop loop{};
        if(!get(0x553CB0,loop) || !lodList.snapshot(loop,count)) {real(entity);return;}
    }
    const auto& list=lodList.entities;
    bool valid=count==lodList.count && i<count && entity && list[i]==uintptr_t(entity);
    bool next=false;
    if(valid && i+1<count && list[i+1]) {
        DWORD a=uintptr_t(entity),b=list[i+1];
        WORD nextModel{};
        if (get(b+0x22,nextModel) && *reinterpret_cast<WORD*>(a+0x22)==nextModel) {
            DWORD g=geometry(a);
            next=g && g==geometry(b);
        }
    }
    if(!valid) {lod.flush(device);lodList.count=0;}
    if (!next && !lod.count) {real(entity);return;}
    submittedDraws=0;captureDraw=true;moreDraws=next;
    real(entity);
    captureDraw=false;
    if(!next || submittedDraws!=1) lod.flush(device);
}
static void __cdecl drawLod(DWORD type,INT base,UINT min,UINT vertices,UINT first,UINT count) {
    auto real=reinterpret_cast<decltype(&drawLod)>(0x7FA320);
    if (mainThread() && captureDraw && !engine::drawing) {
        const auto start=now();
        auto before=measure::groups.load();
        reinterpret_cast<Routine>(0x7FC200)();
        bool sent=false;
        if (++submittedDraws==1)
            sent=lod.append(device,{type,base,min,vertices,first,count},moreDraws);
        else lod.flush(device);
        measure::costs[measure::Objects].charge(measure::elapsed(start,now(),hz),
            measure::groups.load()-before,GetTickCount64());
        if(sent) return;
    }
    real(type,base,min,vertices,first,count);
}
