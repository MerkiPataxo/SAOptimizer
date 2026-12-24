static bool compareObjects(IDirect3DDevice9* d) {
    using namespace sa;
    objects::Batch batch;
    batch.init();
    if(!batch.compiled) return false;
    struct Vertex {float x,y,z;DWORD color;float u,v;};
    const Vertex vertices[]={{-.17f,-.2f,.5f,0xff46ff22,0,0},{0,.2f,.5f,0xff46ff22,0,1},
                             {.17f,-.2f,.5f,0xff46ff22,1,1}};
    const WORD indices[]={0,1,2};
    IDirect3DVertexBuffer9* vb{};
    IDirect3DIndexBuffer9* ib{};
    IDirect3DSurface9 *depth{},*back{},*copy{};
    void* p{};
    constexpr auto fvf=D3DFVF_XYZ|D3DFVF_DIFFUSE|D3DFVF_TEX1;
    if (FAILED(d->CreateVertexBuffer(sizeof vertices,0,fvf,D3DPOOL_DEFAULT,&vb,nullptr)) ||
        FAILED(d->CreateIndexBuffer(sizeof indices,0,D3DFMT_INDEX16,D3DPOOL_DEFAULT,&ib,nullptr)) ||
        FAILED(d->CreateDepthStencilSurface(640,480,D3DFMT_D16,D3DMULTISAMPLE_NONE,0,TRUE,&depth,nullptr)) ||
        FAILED(d->SetDepthStencilSurface(depth)) || FAILED(vb->Lock(0,0,&p,0))) return false;
    std::memcpy(p,vertices,sizeof vertices);vb->Unlock();
    if(FAILED(ib->Lock(0,0,&p,0))) return false;
    std::memcpy(p,indices,sizeof indices);ib->Unlock();
    d->SetStreamSource(0,vb,0,sizeof(Vertex));d->SetIndices(ib);
    d->SetFVF(fvf);d->SetRenderState(D3DRS_LIGHTING,FALSE);
    d->SetRenderState(D3DRS_CULLMODE,D3DCULL_NONE);d->SetRenderState(D3DRS_ZENABLE,D3DZB_TRUE);
    d->SetTextureStageState(0,D3DTSS_COLOROP,D3DTOP_SELECTARG1);
    d->SetTextureStageState(0,D3DTSS_COLORARG1,D3DTA_DIFFUSE);
    if(FAILED(d->GetBackBuffer(0,0,D3DBACKBUFFER_TYPE_MONO,&back)) ||
        FAILED(d->CreateOffscreenPlainSurface(640,480,D3DFMT_X8R8G8B8,D3DPOOL_SYSTEMMEM,&copy,nullptr))) return false;
    static DWORD expected[480][640]{};
    D3DMATRIX view{};view._11=.875f;view._22=.75f;view._33=view._44=1;view._42=.0625f;
    d->SetTransform(D3DTS_VIEW,&view);
    IDirect3DTexture9* texture{};
    if(FAILED(d->CreateTexture(2,2,1,0,D3DFMT_A8R8G8B8,D3DPOOL_MANAGED,&texture,nullptr))) return false;
    D3DLOCKED_RECT texels{};
    if(FAILED(texture->LockRect(0,&texels,nullptr,0))) return false;
    for(int i=0;i<2;++i) {
        auto line=reinterpret_cast<DWORD*>(static_cast<BYTE*>(texels.pBits)+i*texels.Pitch);
        line[0]=i?0xff50ffff:0xffffffff;line[1]=i?0xff9080ff:0xff50ff70;
    }
    texture->UnlockRect(0);
    d->SetTexture(0,texture);
    d->SetTextureStageState(0,D3DTSS_COLOROP,D3DTOP_MODULATE);
    d->SetTextureStageState(0,D3DTSS_COLORARG1,D3DTA_TEXTURE);
    d->SetTextureStageState(0,D3DTSS_COLORARG2,D3DTA_DIFFUSE);
    for(unsigned pass=0;pass<4;++pass) {
        opt.gpu=pass>=2;
        if (FAILED(d->Clear(0,nullptr,D3DCLEAR_TARGET|D3DCLEAR_ZBUFFER,0,1,0)) || FAILED(d->BeginScene())) return false;
        objects::Draw call{D3DPT_TRIANGLELIST,0,0,3,0,1};
        D3DMATRIX world{};world._11=world._22=world._33=world._44=1;
        for(int i=0;i<4;++i) {
            world._41=(i-1.5f)*.5f;world._12=i*.125f;
            d->SetTransform(D3DTS_WORLD,&world);
            if(pass==3 && i==1) d->SetRenderState(D3DRS_ALPHABLENDENABLE,TRUE);
            bool sent=pass && batch.append(d,call,i!=3);
            if((pass==1 || pass==2) && !sent) {printf("LOD recusado %d\n",i);return false;}
            if(!sent && FAILED(call.draw(d))) return false;
            if(pass==3 && i==1) {
                if(sent || batch.count) return false;
                d->SetRenderState(D3DRS_ALPHABLENDENABLE,FALSE);
            }
        }
        D3DMATRIX restored{};UINT f{};
        if(batch.count || batch.broken || FAILED(d->GetTransform(D3DTS_WORLD,&restored)) ||
            std::memcmp(&world,&restored,sizeof world) || FAILED(d->GetStreamSourceFreq(0,&f)) || f!=1 ||
            FAILED(d->GetStreamSourceFreq(1,&f)) || f!=1 || FAILED(d->EndScene()) ||
            FAILED(d->GetRenderTargetData(back,copy))) return false;
        D3DLOCKED_RECT lock{};
        if(FAILED(copy->LockRect(&lock,nullptr,D3DLOCK_READONLY))) return false;
        unsigned changed=0,lit=0;
        for(int y=0;y<480;++y) {
            auto row=reinterpret_cast<const DWORD*>(static_cast<const BYTE*>(lock.pBits)+y*lock.Pitch);
            for(int x=0;x<640;++x) {
                auto rgb=row[x]&0xffffff;
                if(!pass) expected[y][x]=rgb;
                if(rgb) ++lit;
                if(expected[y][x]!=rgb) ++changed;
            }
        }
        copy->UnlockRect();
        printf("LOD %u: pixels=%u diferentes=%u grupos=%u instancias=%u\n",pass,lit,changed,
            measure::groups.load(),measure::instances.load());
        if(!lit || changed || (pass==2 && measure::instances!=4)) return false;
    }
    texture->Release();copy->Release();back->Release();depth->Release();vb->Release();ib->Release();
    return true;
}
