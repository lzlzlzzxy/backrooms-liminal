@echo off
setlocal
set "ROOT=%~dp0"
if exist "%ROOT%dist\BackroomsLiminal.exe" (
    "%ROOT%dist\BackroomsLiminal.exe" %*
    exit /b %errorlevel%
)
if exist "%ROOT%build\Release\BackroomsLiminal.exe" (
    "%ROOT%build\Release\BackroomsLiminal.exe" %*
    exit /b %errorlevel%
)
echo BackroomsLiminal.exe was not found.
echo Run build.bat first, or use dist\BackroomsLiminal.exe from the delivered package.
pause
exit /b 1
