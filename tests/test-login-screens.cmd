@echo off
setlocal
call "C:\Program Files\Microsoft Visual Studio\18\Community\VC\Auxiliary\Build\vcvarsall.bat" x86 >nul
if errorlevel 1 exit /b %errorlevel%
pushd "%~dp0.."
if not exist "obj\LoginScreensTests" mkdir "obj\LoginScreensTests"
if not exist "bin\Tests" mkdir "bin\Tests"
cl /nologo /MP4 /EHsc /std:c++17 /W4 /O2 /DUNICODE /D_UNICODE /I"vendor\detours\src" /Fo:"obj\LoginScreensTests\\" /Fe:"bin\Tests\LoginScreensTests.exe" tests\LoginScreensTests.cpp src\LoginScreens\LoginScreens.cpp src\ScreenArt\ScreenArt.cpp vendor\detours\src\detours.cpp vendor\detours\src\modules.cpp vendor\detours\src\disasm.cpp vendor\detours\src\image.cpp vendor\detours\src\creatwth.cpp /link /BASE:0x400000 /FIXED /DYNAMICBASE:NO d3d9.lib gdiplus.lib ole32.lib user32.lib
if errorlevel 1 goto failed
"bin\Tests\LoginScreensTests.exe"
set "testResult=%errorlevel%"
popd
exit /b %testResult%
:failed
set "testResult=%errorlevel%"
popd
exit /b %testResult%
