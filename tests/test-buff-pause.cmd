@echo off
setlocal
call "C:\Program Files\Microsoft Visual Studio\18\Community\VC\Auxiliary\Build\vcvarsall.bat" x86 >nul
if errorlevel 1 exit /b %errorlevel%
pushd "%~dp0.."
if not exist "obj\BuffPauseTests" mkdir "obj\BuffPauseTests"
cl /nologo /EHsc /std:c++17 /W4 /Fo:"obj\BuffPauseTests\\" /Fe:"obj\BuffPauseTests\BuffPauseTests.exe" /I"vendor\detours\src" tests\BuffPauseTests.cpp src\BuffPause\BuffPause.cpp vendor\detours\src\detours.cpp vendor\detours\src\modules.cpp vendor\detours\src\disasm.cpp vendor\detours\src\image.cpp vendor\detours\src\creatwth.cpp
if errorlevel 1 goto failed
obj\BuffPauseTests\BuffPauseTests.exe 00_reference\rohanclient_unpacked.exe
if errorlevel 1 goto failed
popd
exit /b 0
:failed
popd
exit /b 1
