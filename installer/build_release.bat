@echo off
REM Kinext - Release derleme + kurulum sihirbazi (tek tik)
setlocal enabledelayedexpansion
chcp 65001 >nul
set "ROOT=%~dp0.."
set "VSWHERE=%ProgramFiles(x86)%\Microsoft Visual Studio\Installer\vswhere.exe"
for /f "usebackq delims=" %%i in (`"%VSWHERE%" -latest -products * -property installationPath`) do set "VSDIR=%%i"
if not defined VSDIR (echo [HATA] Visual Studio bulunamadi. & goto :fail)
call "%VSDIR%\VC\Auxiliary\Build\vcvars64.bat" >nul || goto :fail
echo === 1/2 kinext_dashboard.exe derleniyor ===
cmake --build "%ROOT%\out\build" --target kinext_dashboard || goto :fail
echo === 2/2 Kurulum sihirbazi ===
call "%~dp0build_installer.bat"
exit /b 0
:fail
echo.
echo HATA OLDU. Bu pencerenin ekran goruntusunu Claude'a atin.
pause
exit /b 1
