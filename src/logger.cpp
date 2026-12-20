#include "plugin.hpp"
#include <cstdio>
#include <cwchar>
#include <cstdarg>
namespace sa {
// A inicialização da apresentação também pode registrar eventos.
static SRWLOCK logLock=SRWLOCK_INIT;
struct LogLock {
    LogLock() {AcquireSRWLockExclusive(&logLock);}
    ~LogLock() {ReleaseSRWLockExclusive(&logLock);}
};
void log(const char* fmt,...) noexcept {
    if (!opt.log) return;
    wchar_t name[1100]{};
    if (swprintf_s(name,L"%lsSAOptimizer.log",folder.c_str())<0) return;
    char line[1536]{};
    va_list ap;
    va_start(ap,fmt);
    int n=vsnprintf_s(line,sizeof line-3,_TRUNCATE,fmt,ap);
    va_end(ap);
    if (n<0) return;
    line[n++]='\r'; line[n++]='\n';
    LogLock lock;
    HANDLE f=CreateFileW(name,FILE_APPEND_DATA,FILE_SHARE_READ,nullptr,OPEN_ALWAYS,FILE_ATTRIBUTE_NORMAL,nullptr);
    if (f==INVALID_HANDLE_VALUE) { OutputDebugStringA(line); return; }
    DWORD written=0;
    if (!WriteFile(f,line,DWORD(n),&written,nullptr) || written!=DWORD(n)) OutputDebugStringA(line);
    if (!CloseHandle(f)) OutputDebugStringA("SAOptimizer: erro ao fechar log.");
}
}
