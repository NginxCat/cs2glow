@echo off
setlocal

call "C:\Program Files\Microsoft Visual Studio\2022\Community\VC\Auxiliary\Build\vcvars64.bat" >nul
if errorlevel 1 goto :fail

cl /nologo /O2 /std:c++17 /EHsc /W3 /MT /utf-8 ^
    src\main.cpp ^
    /Fe:cs2glow.exe /link user32.lib

if errorlevel 1 goto :fail
echo.
echo Built: cs2glow.exe
goto :eof

:fail
echo Build failed.
exit /b 1