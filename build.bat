@echo off
rem Builds Ragol Survivors. Double-click, or: build.bat [all|xbox|pc]. Tuning knobs: src\config.h
set WHAT=%1
if "%WHAT%"=="" set WHAT=all
pushd "%~dp0"
set CHERE_INVOKING=1
C:\msys64\usr\bin\bash.exe -lc "./build.sh %WHAT%"
if errorlevel 1 (echo. & echo BUILD FAILED) else (echo. & echo Build OK)
popd
if "%1"=="" pause
