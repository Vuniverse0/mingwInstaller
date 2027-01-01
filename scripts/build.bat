@echo off
rem Usage: scripts\build.bat release|debug
rem Compiler: the folder in MINGW_DIR if it is set, else the one bundled with CLion, else the one in PATH.
rem Extra CMake options can be given in INSTALLER_CMAKE_ARGS.
setlocal EnableExtensions

if /i "%~1"=="debug" (
    set "CONFIG=Debug"
    set "OUTPUT=mingwInstaller-debug.exe"
) else if /i "%~1"=="release" (
    set "CONFIG=Release"
    set "OUTPUT=mingwInstaller.exe"
) else (
    echo Usage: %~nx0 release^|debug
    exit /b 2
)

pushd "%~dp0.."
rem ProgramW6432 is the 64-bit folder even when the script is started from a 32-bit program.
set "PROGRAMS=%ProgramFiles%"
if defined ProgramW6432 set "PROGRAMS=%ProgramW6432%"
set "CLION="
for /f "delims=" %%D in ('dir /b /ad /on "%LOCALAPPDATA%\Programs\CLion*" 2^>nul') do call :use_clion "%LOCALAPPDATA%\Programs\%%D"
for /f "delims=" %%D in ('dir /b /ad /on "%PROGRAMS%\JetBrains\CLion*" 2^>nul') do call :use_clion "%PROGRAMS%\JetBrains\%%D"

if defined CLION set "PATH=%CLION%\bin\cmake\win\x64\bin;%CLION%\bin\ninja\win\x64;%CLION%\bin\mingw\bin;%PATH%"
if defined MINGW_DIR set "PATH=%MINGW_DIR%\bin;%PATH%"

set "CMAKE_EXE="
set "NINJA_EXE="
set "GCC_EXE="
set "GXX_EXE="
for %%F in (cmake.exe) do set "CMAKE_EXE=%%~$PATH:F"
for %%F in (ninja.exe) do set "NINJA_EXE=%%~$PATH:F"
for %%F in (gcc.exe) do set "GCC_EXE=%%~$PATH:F"
for %%F in (g++.exe) do set "GXX_EXE=%%~$PATH:F"
if not defined CMAKE_EXE echo CMake was not found.
if not defined NINJA_EXE echo Ninja was not found.
if not defined GXX_EXE echo MinGW g++ was not found.
if not defined CMAKE_EXE goto notools
if not defined NINJA_EXE goto notools
if not defined GXX_EXE goto notools
echo Compiler: %GXX_EXE%
echo CMake:    %CMAKE_EXE%
echo.

set "BUILD=build\script-%CONFIG%"
"%CMAKE_EXE%" -S . -B "%BUILD%" -G Ninja "-DCMAKE_BUILD_TYPE=%CONFIG%" "-DCMAKE_MAKE_PROGRAM=%NINJA_EXE%" "-DCMAKE_C_COMPILER=%GCC_EXE%" "-DCMAKE_CXX_COMPILER=%GXX_EXE%" %INSTALLER_CMAKE_ARGS%
if errorlevel 1 goto failed
"%CMAKE_EXE%" --build "%BUILD%" --target mingwInstaller
if errorlevel 1 goto failed

if not exist dist mkdir dist
copy /y "%BUILD%\mingwInstaller.exe" "dist\%OUTPUT%" >nul
if errorlevel 1 (
    echo Can't write dist\%OUTPUT%. Close the installer if it is running.
    goto failed
)
echo.
echo Done: %CD%\dist\%OUTPUT%
popd
exit /b 0

:notools
echo Install CLion, or add these tools to PATH. The folder of MinGW can be given in MINGW_DIR.

:failed
echo.
echo BUILD FAILED
popd
exit /b 1

:use_clion
if exist "%~1\bin\cmake\win\x64\bin\cmake.exe" set "CLION=%~1"
exit /b 0
