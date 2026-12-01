@echo off
REM Kinext - Release derleme + kurulum sihirbazi (tek tik)
setlocal enabledelayedexpansion
chcp 65001 >nul
for %%I in ("%~dp0..") do set "ROOT=%%~fI"
set "VSWHERE=%ProgramFiles(x86)%\Microsoft Visual Studio\Installer\vswhere.exe"
for /f "usebackq delims=" %%i in (`"%VSWHERE%" -latest -products * -property installationPath`) do set "VSDIR=%%i"
if not defined VSDIR (echo [HATA] Visual Studio bulunamadi. & goto :fail)
call "%VSDIR%\VC\Auxiliary\Build\vcvars64.bat" >nul || goto :fail
REM Derleme klasoru yoksa ya da proje baska bir yere tasindiysa CMake'i bastan yapilandir
set "NEEDCFG=1"
if exist "%ROOT%\out\build\CMakeCache.txt" (
  findstr /i /c:"CMAKE_HOME_DIRECTORY:INTERNAL=%ROOT:\=/%" "%ROOT%\out\build\CMakeCache.txt" >nul && set "NEEDCFG=0"
)
if "!NEEDCFG!"=="1" (
  echo === 0/2 CMake yapilandiriliyor ===
  if exist "%ROOT%\out\build" rmdir /s /q "%ROOT%\out\build"
  cmake -S "%ROOT%" -B "%ROOT%\out\build" -G Ninja -DCMAKE_BUILD_TYPE=Release -DCMAKE_TOOLCHAIN_FILE="%VSDIR%\VC\vcpkg\scripts\buildsystems\vcpkg.cmake" || goto :fail
)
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
