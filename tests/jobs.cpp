#include "hooks/temporary.hpp"
#include "hooks/ahead.hpp"
#include <thread>
#include <cstdio>
#include <cstdlib>
#include <algorithm>
#include <memory>

using namespace sa;
static std::atomic<int> outstanding{};
static void* __cdecl take(size_t n,uint32_t) {
    auto p=std::malloc(n); if (p) ++outstanding; return p;
}
static void __cdecl discard(void* p) {
    if (p) --outstanding;
    std::free(p);
}
static void* __cdecl change(void* p,size_t n,uint32_t) {
    return std::realloc(p,n);
}
static void* __cdecl clearBlock(size_t n,size_t unit,uint32_t) {
    auto p=std::calloc(n,unit); if (p) ++outstanding;return p;
}
#define CHECK(x) do { if (!(x)) {printf("Falha na linha %d: %s\n",__LINE__,#x);return false;} } while(0)
static bool testPool() {
    using namespace temporary;
    CHECK(tableFits(0x10000) && tableFits(0x90000000) && tableFits(0xfffffebc));
    CHECK(!tableFits(0xfffffec0) && !tableFits(0x80000001) && !tableFits(0));
    std::array<BYTE,12> code{0xE9,0x0A,0x4D,0x0F,0};
    CHECK(originalFree(0x72F430,code));
    CHECK(!originalFree(0x72F420,code));
    ++code[1];
    CHECK(!originalFree(0x72F430,code));
    original={take,discard,change,clearBlock};
    active=true;
    constexpr uint32_t hint=0x10040;
    CHECK(!eligible(4097,hint) && !eligible(100,0x40040) && !eligible(50,0x01010000));
    auto p=static_cast<BYTE*>(zeroed(32,4,hint));
    CHECK(p && p[127]==0);
    memset(p,0xAB,128);
    release(p);
    CHECK(prepare());
    auto second=static_cast<BYTE*>(zeroed(16,8,hint));
    CHECK(p==second && stats.clearedHits==1);
    CHECK(std::all_of(second,second+128,[](auto x){return x==0;}));
    release(second);
    auto plain=allocate(128,hint);
    CHECK(plain && plain!=second);
    release(plain);
    auto retry=allocate(128,hint);
    CHECK(plain==retry);
    auto grew=resize(retry,9000,hint);
    CHECK(grew);
    release(grew);
    auto different=allocate(128,0x20040);
    CHECK(different);
    release(different);
    opt.adaptive=true;budget=0;
    for(unsigned i=0;i<512;++i) trimOne();
    CHECK(stats.retained==0 && !prepare());
    opt.adaptive=false;budget=2u<<20;
    const int initial=outstanding;
    release(take(128,hint));
    CHECK(outstanding==initial);
    std::atomic_bool running=true,wrong=false;
    std::thread helper([&]{while(running) {if (!prepare()) std::this_thread::yield();}});
    std::array<std::thread,4> clients;
    for (auto& t:clients) t=std::thread([&]{
        for (unsigned i=0;i<10000;++i) {
            size_t size=64u<<(i%5);
            auto b=static_cast<BYTE*>(zeroed(size,1,hint));
            if (!b) {wrong=true;break;}
            if (!std::all_of(b,b+size,[](auto x){return x==0;})) wrong=true;
            memset(b,0xA4,size);
            release(b);
        }
    });
    for (auto& t:clients) t.join();
    running=false;helper.join();
    CHECK(!wrong && stats.retained<=2097152);
    auto inUse=allocate(32,hint);
    CHECK(inUse);
    drain();
    CHECK(outstanding==1 && stats.retained==0);
    original.release(inUse);
    CHECK(outstanding==0);
    printf("RW simulado: 40000 alocacoes concorrentes, acertos=%u preparadas=%u pendentes=%d\n",
        stats.hits.load(),stats.prepared.load(),outstanding.load());
    return true;
}
struct SampleFile {
    wchar_t name[MAX_PATH]{};
    HANDLE h=INVALID_HANDLE_VALUE;
    ~SampleFile() {
        if (h!=INVALID_HANDLE_VALUE) {CloseHandle(h);DeleteFileW(name);}
    }
};
static bool testIO() {
    using namespace ahead;
    Archive file{"models/test.img",0,0x01000000};
    Entry e{};e.state=2;e.img=1;e.offset=2;e.sectors=512;
    Region r{};
    CHECK(plan(e,file,r) && r.start==4096 && r.bytes==maxBytes && r.id==1);
    e.state=3;CHECK(!plan(e,file,r));e.state=2;
    e.offset=0x200000; CHECK(!plan(e,file,r));
    e.offset=2;e.img=8;CHECK(!plan(e,file,r));
    e.img=1;CHECK(plan(e,file,r));
    SampleFile img;
    wchar_t dir[MAX_PATH]{};
    auto n=GetTempPathW(MAX_PATH,dir);
    CHECK(n && n<MAX_PATH-40);
    swprintf_s(img.name,MAX_PATH,L"%lsSAOptimizer-%lu.img",dir,GetCurrentProcessId());
    HANDLE out=CreateFileW(img.name,GENERIC_WRITE,0,nullptr,CREATE_NEW,FILE_ATTRIBUTE_NORMAL,nullptr);
    CHECK(out!=INVALID_HANDLE_VALUE);
    const auto size=2*maxBytes+4096;
    auto data=std::make_unique<BYTE[]>(size);
    for (size_t i=0;i<size;++i) data[i]=BYTE((i*13+i/2011)%251);
    DWORD written{};
    const BOOL ok=WriteFile(out,data.get(),size,&written,nullptr);
    CloseHandle(out);
    CHECK(ok && written==size);
    img.h=CreateFileW(img.name,GENERIC_READ,FILE_SHARE_READ,nullptr,OPEN_EXISTING,0,nullptr);
    CHECK(img.h!=INVALID_HANDLE_VALUE);
    CHECK(SetFilePointer(img.h,123,nullptr,FILE_BEGIN)==123);
    auto lanes=std::make_unique<Lane[]>(2);
    CHECK(!lanes[0].open(img.h,{1,size,2048}));
    CHECK(lanes[0].open(img.h,r));
    CHECK(lanes[1].open(img.h,{1,maxBytes+4096,maxBytes}));
    CHECK(!lanes[0].open(img.h,r));
    for (auto i:{0,1}) {
        auto& l=lanes[i];
        for (int j=0;j<500 && l.busy;++j) {l.poll();Sleep(1);}
        CHECK(!l.busy && l.completed==1 && l.failed==0);
        CHECK(!memcmp(l.data.data(),data.get()+l.region.start,l.region.bytes));
        CHECK(l.open(img.h,r));
        l.finish();
        CHECK(!l.busy && l.completed+l.cancelled==2 && !l.failed);
    }
    CHECK(SetFilePointer(img.h,0,nullptr,FILE_CURRENT)==123);
    puts("IMG sintetico: 2 leituras simultaneas, conteudo, limites, encerramento e posicao OK");
    return true;
}
int main() {return testPool() && testIO() ? 0 : 1;}
