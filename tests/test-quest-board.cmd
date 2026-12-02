@echo off
setlocal
call "C:\Program Files\Microsoft Visual Studio\18\Community\VC\Auxiliary\Build\vcvarsall.bat" x86 >nul
if errorlevel 1 exit /b %errorlevel%
pushd "%~dp0.."
if not exist "obj\QuestBoardTests" mkdir "obj\QuestBoardTests"
cl /nologo /EHsc /std:c++17 /W4 /Fo:"obj\QuestBoardTests\\" /Fe:"obj\QuestBoardTests\QuestBoardClientTests.exe" tests\QuestBoardClientTests.cpp
if errorlevel 1 goto failed
obj\QuestBoardTests\QuestBoardClientTests.exe
if errorlevel 1 goto failed
popd
exit /b 0
:failed
popd
exit /b 1
