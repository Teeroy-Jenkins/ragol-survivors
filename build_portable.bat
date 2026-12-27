@echo off
rem Builds the portable Windows copy: dist\RagolSurvivors-VERSION\ + .zip (version = top of patchnotes.txt). Double-click to run.
pushd "%~dp0"
set CHERE_INVOKING=1
C:\msys64\usr\bin\bash.exe -lc "./tools/portable.sh"
if errorlevel 1 (echo. & echo PORTABLE BUILD FAILED) else (echo. & echo Portable build OK: see dist\RagolSurvivors-^<version^>.zip)
popd
pause
