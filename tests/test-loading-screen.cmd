@echo off
setlocal
call "C:\Program Files\Microsoft Visual Studio\18\Community\VC\Auxiliary\Build\vcvarsall.bat" x86 >nul
if errorlevel 1 exit /b %errorlevel%
pushd "%~dp0.."
if not exist "obj\LoadingScreenTests" mkdir "obj\LoadingScreenTests"
if not exist "bin\Tests" mkdir "bin\Tests"
cl /nologo /MP4 /EHsc /std:c++17 /W4 /O2 /DUNICODE /D_UNICODE /I"vendor\detours\src" /Fo:"obj\LoadingScreenTests\\" /Fe:"bin\Tests\LoadingScreenTests.exe" tests\LoadingScreenTests.cpp src\LoadingScreen\LoadingScreen.cpp src\ScreenArt\ScreenArt.cpp vendor\detours\src\detours.cpp vendor\detours\src\modules.cpp vendor\detours\src\disasm.cpp vendor\detours\src\image.cpp vendor\detours\src\creatwth.cpp /link d3d9.lib gdiplus.lib ole32.lib user32.lib
if errorlevel 1 goto failed
"bin\Tests\LoadingScreenTests.exe"
set "testResult=%errorlevel%"
popd
exit /b %testResult%
:failed
set "testResult=%errorlevel%"
popd
exit /b %testResult%
