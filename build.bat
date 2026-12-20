@echo off
rem build.bat        -> release build in build\
rem build.bat dev    -> build with in-game dump/self test in build-dev\
call "C:\Program Files (x86)\Microsoft Visual Studio\18\BuildTools\VC\Auxiliary\Build\vcvars64.bat" >nul
if not defined GEODE_SDK set GEODE_SDK=C:\GeodeSDK
set PATH=C:\Program Files (x86)\Microsoft Visual Studio\18\BuildTools\Common7\IDE\CommonExtensions\Microsoft\CMake\CMake\bin;C:\Program Files (x86)\Microsoft Visual Studio\18\BuildTools\Common7\IDE\CommonExtensions\Microsoft\CMake\Ninja;%PATH%
cd /d "%~dp0"
set CPM_SOURCE_CACHE=%~dp0.cpm
set OUT=build
set DEV=OFF
if "%1"=="dev" set OUT=build-dev
if "%1"=="dev" set DEV=ON
cmake -B %OUT% -G Ninja -DYFAD_DEVTOOLS=%DEV% -DGEODE_DONT_INSTALL_MODS=ON -DCMAKE_BUILD_TYPE=RelWithDebInfo -DCMAKE_CXX_SCAN_FOR_MODULES=OFF -DFMT_MODULE=OFF -DCMAKE_C_COMPILER="C:/Program Files/LLVM/bin/clang-cl.exe" -DCMAKE_CXX_COMPILER="C:/Program Files/LLVM/bin/clang-cl.exe" -DCMAKE_LINKER="C:/Program Files/LLVM/bin/lld-link.exe" || exit /b 1
cmake --build %OUT% || exit /b 1
