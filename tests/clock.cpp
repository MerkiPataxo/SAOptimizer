#include "plugin.hpp"
#include <cstdio>
#include <cstdarg>
#include <cstring>

static bool received=false;
namespace sa {
void log(const char* fmt,...) noexcept {
    char line[1024]{};
    va_list args;
    va_start(args,fmt);
    const auto n=vsnprintf_s(line,sizeof line,_TRUNCATE,fmt,args);
    va_end(args);
    if (n>0) {
        puts(line);
        if (strstr(line,"n=30 ") && strstr(line,"p99=")) received=true;
    }
}
}
int main() {
    using namespace sa;
    if (!initClock()) return 1;
    opt.stats=true;
    opt.timer=true;
    opt.fps=60;
    enabled=true;
    LARGE_INTEGER freq{};
    if (!QueryPerformanceFrequency(&freq)) return 2;
    const auto first=now();
    for (int i=0;i<31;++i) {
        auto start=now();
        pace();
        auto before=now();
        submitted(start,before,now());
    }
    auto elapsed=double(now()-first)/double(freq.QuadPart);
    const bool error=timerErrors.load() || drops.load();
    flush(true);
    invalidateClock();
    enabled=false;
    if (!received || error || elapsed<0.46 || elapsed>3.0) return 3;
    return 0;
}
