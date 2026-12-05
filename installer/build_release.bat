@echo off
REM Kinext - Release derleme + kurulum sihirbazi (tek tik)
setlocal enabledelayedexpansion
chcp 65001 >nul
for %%I in ("%~dp0..") do set "ROOT=%%~fI"
set "VSWHERE=%ProgramFiles(x86)%\Microsoft Visual Studio\Installer\vswhere.exe"
for /f "usebackq delims=" %%i in (`"%VSWHERE%" -latest -products * -property installationPath`) do set "VSDIR=%%i"
if not defined VSDIR (echo [HATA] Visual Studio bulunamadi. & goto :fail)
call "%VSDIR%\VC\Auxiliary\Build\vcvars64.bat" >nul || goto :fail
REM --- Surum numarasi: bos birakilirsa mevcut surum kullanilir ---
for /f "tokens=3 delims=() " %%v in ('findstr /b /c:"project(Kinext VERSION" "%ROOT%\CMakeLists.txt"') do set "CUR=%%v"
echo.
echo Mevcut surum: !CUR!
set "KVER="
set /p "KVER=Verilecek surum numarasi (or. 1.4.9, Enter = !CUR!): "
if not defined KVER set "KVER=!CUR!"
echo !KVER!| findstr /r "^[0-9][0-9]*\.[0-9][0-9]*\.[0-9][0-9]*$" >nul || (echo [HATA] Surum X.Y.Z biciminde olmali, or. 1.4.9 & goto :fail)
if not "!KVER!"=="!CUR!" (
  powershell -NoProfile -Command "$f='%ROOT%\CMakeLists.txt'; $t=[IO.File]::ReadAllText($f) -replace 'project\(Kinext VERSION [0-9.]+','project(Kinext VERSION !KVER!'; [IO.File]::WriteAllText($f,$t)" || goto :fail
  powershell -NoProfile -Command "$f='%ROOT%\installer\kinext.iss'; $t=[IO.File]::ReadAllText($f) -replace '#define AppVersion\s+\x22[0-9.]+\x22',('#define AppVersion   '+[char]34+'!KVER!'+[char]34) -replace 'Kinext [0-9.]+ - kurulum','Kinext !KVER! - kurulum'; [IO.File]::WriteAllText($f,$t,(New-Object Text.UTF8Encoding $true))" || goto :fail
  echo Surum !KVER! olarak ayarlandi.
)
echo.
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
