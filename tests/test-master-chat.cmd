@echo off
setlocal
call "C:\Program Files\Microsoft Visual Studio\18\Community\VC\Auxiliary\Build\vcvarsall.bat" x86 >nul
if errorlevel 1 exit /b %errorlevel%
pushd "%~dp0.."
if not exist "obj\MasterChatTests" mkdir "obj\MasterChatTests"
cl /nologo /EHsc /std:c++17 /W4 /Fo:"obj\MasterChatTests\\" /Fe:"obj\MasterChatTests\MasterChatTests.exe" tests\MasterChatClientTests.cpp
if errorlevel 1 goto failed
obj\MasterChatTests\MasterChatTests.exe %*
if errorlevel 1 goto failed
popd
exit /b 0
:failed
popd
exit /b 1
