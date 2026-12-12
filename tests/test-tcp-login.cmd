@echo off
setlocal
pushd "%~dp0.."
call "C:\Program Files\Microsoft Visual Studio\18\Community\VC\Auxiliary\Build\vcvarsall.bat" x86 >nul
if errorlevel 1 goto failed
if not exist "obj\TcpLoginTests" mkdir "obj\TcpLoginTests"
cl /nologo /EHsc /std:c++17 /W4 /WX /DNOMINMAX /DWIN32_LEAN_AND_MEAN /MT /Fo:"obj\TcpLoginTests\\" /Fe:"obj\TcpLoginTests\TcpLoginTests.exe" tests\TcpLoginTests.cpp src\Auth\TcpLoginClient.cpp shared\NovaChannel.cpp shared\NovaChannelCng.cpp
if errorlevel 1 goto failed
obj\TcpLoginTests\TcpLoginTests.exe %*
if errorlevel 1 goto failed
popd
exit /b 0
:failed
set "result=%errorlevel%"
popd
exit /b %result%
