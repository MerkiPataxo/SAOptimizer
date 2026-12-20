@echo off
setlocal
cd /d "%~dp0"
where cmake.exe >nul 2>nul
if errorlevel 1 (
  echo Instale o CMake 3.24 ou superior e abra o Developer Command Prompt do Visual Studio 2022.
  exit /b 1
)
cmake -S . -B build -G "Visual Studio 17 2022" -A Win32 -T v143 || exit /b 1
cmake --build build --config Release --parallel || exit /b 1
ctest --test-dir build -C Release --output-on-failure || exit /b 1
echo Saida em build\Release\SAOptimizer.asi e SAOptimizer.ini
endlocal
