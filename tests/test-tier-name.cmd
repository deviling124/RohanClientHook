@echo off
setlocal
call "C:\Program Files\Microsoft Visual Studio\18\Community\VC\Auxiliary\Build\vcvarsall.bat" x86 >nul
if errorlevel 1 exit /b %errorlevel%
pushd "%~dp0.."
if not exist "obj\TierNameTests" mkdir "obj\TierNameTests"
cl /nologo /EHsc /std:c++17 /W4 /Fo:"obj\TierNameTests\\" /Fe:"obj\TierNameTests\TierNameTests.exe" tests\TierNameTests.cpp
if errorlevel 1 goto failed
obj\TierNameTests\TierNameTests.exe
if errorlevel 1 goto failed
popd
exit /b 0
:failed
popd
exit /b 1
