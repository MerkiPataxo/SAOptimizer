#include <windows.h>
#include <filesystem>
#include <fstream>
#include <string>
#include <iterator>
int wmain(int argc,wchar_t** argv) {
    if (argc!=2) return 1;
    auto path=std::filesystem::path(argv[1]).parent_path()/L"SAOptimizer.log";
    const auto start=std::filesystem::exists(path) ? std::filesystem::file_size(path) : 0;
    if (!LoadLibraryW(argv[1])) return 2;
    for (int i=0;i<50;++i) {
        Sleep(100);
        std::ifstream file(path,std::ios::binary);
        if (!file.seekg(static_cast<std::streamoff>(start))) continue;
        std::string data{std::istreambuf_iterator<char>(file),std::istreambuf_iterator<char>()};
        if (data.find("Nenhum hook instalado.")!=std::string::npos &&
            data.find("GTA incompat")!=std::string::npos) return 0;
    }
    return 3;
}
