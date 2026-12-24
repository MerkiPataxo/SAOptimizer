#pragma once
#include "plugin.hpp"
#include <array>
#include <cwchar>
namespace sa::ahead {
constexpr DWORD sector=2048, maxBytes=256*1024;
struct Entry {
    int16_t next,prev,cdNext;
    uint8_t flags,img;
    DWORD offset,sectors;
    uint8_t state,pad[3];
};
struct Archive { char name[40]; DWORD player,handle; };
static_assert(sizeof(Entry)==20 && sizeof(Archive)==48);
struct Region {
    DWORD id{},start{},bytes{};
    bool operator==(const Region&) const=default;
};
inline bool plan(const Entry& e,const Archive& file,Region& r,bool speculative=false) {
    if (e.state!=(speculative?0:2) || e.img>=8 || !e.sectors || e.offset>=0x200000 ||
        e.sectors>0x200000-e.offset || !file.name[0] || (file.handle&0xFFFFFF) ||
        (file.handle>>24)>=32) return false;
    r={file.handle>>24,e.offset*sector,std::min<DWORD>(e.sectors,maxBytes/sector)*sector};
    return true;
}

struct Lane {
    HANDLE file=INVALID_HANDLE_VALUE;
    OVERLAPPED io{};
    Region region{};
    std::array<BYTE,maxBytes> data{};
    bool busy=false;
    unsigned issued{},completed{},failed{},cancelled{};
    uint64_t bytes{};
    Lane()=default;
    Lane(const Lane&)=delete;
    Lane& operator=(const Lane&)=delete;

    bool open(HANDLE source,Region r) noexcept {
        if (busy || !source || source==INVALID_HANDLE_VALUE || !r.bytes || r.bytes>maxBytes ||
            r.bytes%sector || r.start%sector) return false;
        // Um novo handle mantém a posição de leitura e os eventos do GTA intactos.
        auto h=ReOpenFile(source,GENERIC_READ,FILE_SHARE_READ,FILE_FLAG_OVERLAPPED|FILE_FLAG_RANDOM_ACCESS);
        if (h==INVALID_HANDLE_VALUE) return false;
        LARGE_INTEGER size{};
        wchar_t path[1024]{};
        DWORD n=GetFinalPathNameByHandleW(h,path,1024,FILE_NAME_OPENED);
        if (n<4 || n>=1024 || _wcsicmp(path+n-4,L".img")!=0 || GetFileType(h)!=FILE_TYPE_DISK ||
            !GetFileSizeEx(h,&size) || size.QuadPart<LONGLONG(r.start)+r.bytes) {
            CloseHandle(h);return false;
        }
        if (!io.hEvent) io.hEvent=CreateEventW(nullptr,TRUE,FALSE,nullptr);
        const auto event=io.hEvent;
        if (!event || !ResetEvent(event)) {CloseHandle(h);return false;}
        io={};io.hEvent=event;io.Offset=r.start;
        file=h;region=r;
        FILE_IO_PRIORITY_HINT_INFO hint{IoPriorityHintVeryLow};
        SetFileInformationByHandle(file,FileIoPriorityHintInfo,&hint,sizeof hint);
        DWORD amount=0;
        if (!ReadFile(file,data.data(),r.bytes,&amount,&io) && GetLastError()!=ERROR_IO_PENDING) {
            ++failed; CloseHandle(file);file=INVALID_HANDLE_VALUE;return false;
        }
        busy=true;++issued;return true;
    }
    void poll(bool cancel=false) noexcept {
        if (!busy) return;
        if (cancel) CancelIoEx(file,&io);
        DWORD got=0;
        if (GetOverlappedResult(file,&io,&got,cancel?TRUE:FALSE)) {
            if (got==region.bytes) {++completed;bytes+=got;} else ++failed;
        } else {
            const auto err=GetLastError();
            if (err==ERROR_IO_INCOMPLETE && !cancel) return;
            if (err==ERROR_OPERATION_ABORTED) ++cancelled; else ++failed;
        }
        CloseHandle(file);file=INVALID_HANDLE_VALUE;busy=false;
    }
    void finish() noexcept {
        poll(true);
        if (io.hEvent) CloseHandle(io.hEvent);
        io.hEvent=nullptr;
    }
};
}
