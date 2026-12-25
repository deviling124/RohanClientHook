@echo off
setlocal
call "C:\Program Files\Microsoft Visual Studio\18\Community\VC\Auxiliary\Build\vcvarsall.bat" x86 >nul
if errorlevel 1 exit /b %errorlevel%
pushd "%~dp0.."
if not exist "obj\GuildColorTests" mkdir "obj\GuildColorTests"
cl /nologo /EHsc /std:c++17 /W4 /DGUILD_COLOR_TESTING /I vendor\detours\src /Fo:"obj\GuildColorTests\\" /Fe:"obj\GuildColorTests\GuildColorTests.exe" tests\GuildColorTests.cpp src\GuildColor\GuildColor.cpp vendor\detours\src\detours.cpp vendor\detours\src\modules.cpp vendor\detours\src\disasm.cpp
if errorlevel 1 goto failed
obj\GuildColorTests\GuildColorTests.exe
if errorlevel 1 goto failed
popd
exit /b 0
:failed
popd
exit /b 1
