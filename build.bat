@echo off
setlocal EnableExtensions
set "ROOT=%~dp0"
set "CMAKE=cmake"
set "VSWHERE=%ProgramFiles(x86)%\Microsoft Visual Studio\Installer\vswhere.exe"
if exist "%VSWHERE%" (
    for /f "usebackq tokens=*" %%i in (`"%VSWHERE%" -latest -products * -requires Microsoft.Component.MSBuild -property installationPath`) do (
        if exist "%%i\Common7\IDE\CommonExtensions\Microsoft\CMake\CMake\bin\cmake.exe" set "CMAKE=%%i\Common7\IDE\CommonExtensions\Microsoft\CMake\CMake\bin\cmake.exe"
    )
)
echo Using CMake: "%CMAKE%"
"%CMAKE%" -S "%ROOT%." -B "%ROOT%build" -G "Visual Studio 17 2022" -A x64
if errorlevel 1 exit /b 1
"%CMAKE%" --build "%ROOT%build" --config Release --target BackroomsLiminal --parallel
if errorlevel 1 exit /b 1
echo.
echo Build OK: %ROOT%build\Release\BackroomsLiminal.exe
echo Shaders were copied next to the executable. Run run.bat to play.
endlocal
