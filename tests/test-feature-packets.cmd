@echo off
setlocal
call "C:\Program Files\Microsoft Visual Studio\18\Community\VC\Auxiliary\Build\vcvarsall.bat" x86 >nul
if errorlevel 1 exit /b %errorlevel%
pushd "%~dp0.."
if not exist "obj\FeaturePacketTests" mkdir "obj\FeaturePacketTests"
cl /nologo /EHsc /std:c++17 /W4 /Fo:"obj\FeaturePacketTests\\" /Fe:"obj\FeaturePacketTests\FeaturePacketClientTests.exe" tests\FeaturePacketClientTests.cpp
if errorlevel 1 goto failed
obj\FeaturePacketTests\FeaturePacketClientTests.exe
if errorlevel 1 goto failed
popd
exit /b 0
:failed
popd
exit /b 1
