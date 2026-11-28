@echo off
setlocal EnableExtensions
cd /d "%~dp0"
title Markdown Author - build

rem ---------------------------------------------------------------------------
rem  Configure and compile Markdown Author on Windows.
rem
rem    build.bat                 Release build in build\
rem    build.bat Debug           Debug build in build\
rem    build.bat Release clean   wipe build\ first, then build
rem
rem  Uses the generator already recorded in build\CMakeCache.txt when there is
rem  one, otherwise MinGW Makefiles if MinGW is on PATH, otherwise whatever
rem  CMake picks by default (usually Visual Studio).
rem ---------------------------------------------------------------------------

echo.
echo  Markdown Author - build
echo  =======================
echo.

set "CONFIG=Release"
set "DO_CLEAN="

:parse_args
if "%~1"=="" goto :args_done
set "KNOWN="
if /i "%~1"=="release" (set "CONFIG=Release" & set "KNOWN=1")
if /i "%~1"=="debug" (set "CONFIG=Debug" & set "KNOWN=1")
if /i "%~1"=="clean" (set "DO_CLEAN=1" & set "KNOWN=1")
if /i "%~1"=="--clean" (set "DO_CLEAN=1" & set "KNOWN=1")
if /i "%~1"=="-h" goto :usage
if /i "%~1"=="--help" goto :usage
if /i "%~1"=="help" goto :usage
if not defined KNOWN (
  echo  [ERROR] Unknown argument: %~1
  echo.
  goto :usage_bad
)
shift
goto :parse_args

:args_done
if not exist "CMakeLists.txt" (
  echo  [ERROR] CMakeLists.txt was not found next to this script.
  goto :fail
)

set "APP_VERSION="
for /f "tokens=3" %%V in ('findstr /c:"project(MarkdownAuthor VERSION" CMakeLists.txt') do set "APP_VERSION=%%V"
if defined APP_VERSION echo  Version: %APP_VERSION%
echo  Config:  %CONFIG%
echo.

where cmake >nul 2>nul
if errorlevel 1 (
  echo  [ERROR] CMake was not found in PATH.
  echo          Install CMake 3.16 or newer: https://cmake.org/download/
  goto :fail
)

set "BUILD_DIR=build"

if defined DO_CLEAN (
  if exist "%BUILD_DIR%" (
    echo  Removing %BUILD_DIR%\ ...
    rmdir /s /q "%BUILD_DIR%"
    if exist "%BUILD_DIR%" (
      echo  [ERROR] Could not remove %BUILD_DIR%\. Close any program using files in it.
      goto :fail
    )
  )
)

rem Reuse the generator of an existing configuration so the cache stays valid.
set "GENERATOR="
if exist "%BUILD_DIR%\CMakeCache.txt" (
  for /f "tokens=2 delims==" %%G in ('findstr /b /c:"CMAKE_GENERATOR:INTERNAL=" "%BUILD_DIR%\CMakeCache.txt"') do set "GENERATOR=%%G"
)

if defined GENERATOR (
  echo  [1/3] Reusing generator: %GENERATOR%
) else (
  where mingw32-make >nul 2>nul
  if not errorlevel 1 (
    where g++ >nul 2>nul
    if not errorlevel 1 set "GENERATOR=MinGW Makefiles"
  )
  if not defined GENERATOR (
    echo  [1/3] No MinGW toolchain found, using the CMake default generator.
  ) else (
    echo  [1/3] Using generator: %GENERATOR%
  )
)

rem Single-config generators take CMAKE_BUILD_TYPE; Visual Studio does not.
set "MULTI_CONFIG=1"
if defined GENERATOR (
  set "MULTI_CONFIG=0"
  if /i not "%GENERATOR%"=="MinGW Makefiles" if /i not "%GENERATOR%"=="Ninja" if /i not "%GENERATOR%"=="NMake Makefiles" set "MULTI_CONFIG=1"
)

echo  [2/3] Configuring %CONFIG% ...
if defined GENERATOR (
  if "%MULTI_CONFIG%"=="0" (
    cmake -S . -B "%BUILD_DIR%" -G "%GENERATOR%" -DCMAKE_BUILD_TYPE=%CONFIG%
  ) else (
    cmake -S . -B "%BUILD_DIR%" -G "%GENERATOR%"
  )
) else (
  cmake -S . -B "%BUILD_DIR%"
)
if errorlevel 1 goto :fail

echo  [3/3] Compiling ...
if "%MULTI_CONFIG%"=="1" (
  cmake --build "%BUILD_DIR%" --config %CONFIG% --parallel
) else (
  cmake --build "%BUILD_DIR%" --parallel
)
if errorlevel 1 goto :fail

set "APP_EXE=%BUILD_DIR%\Markdown-Author.exe"
if not exist "%APP_EXE%" if exist "%BUILD_DIR%\%CONFIG%\Markdown-Author.exe" set "APP_EXE=%BUILD_DIR%\%CONFIG%\Markdown-Author.exe"
if not exist "%APP_EXE%" (
  echo.
  echo  [ERROR] The build succeeded but Markdown-Author.exe was not found.
  goto :fail
)

for %%F in ("%APP_EXE%") do set "APP_BYTES=%%~zF"
set /a APP_KB=%APP_BYTES% / 1024

echo.
echo  Build succeeded:
echo    %CD%\%APP_EXE%  (%APP_KB% KB^)
echo.
echo  Run it with:  %APP_EXE%
echo  Self-test:    %APP_EXE% --self-test
echo.
exit /b 0

:usage
echo  Usage: build.bat [Release^|Debug] [clean]
echo.
echo    Release   optimised build (default)
echo    Debug     symbols, no optimisation
echo    clean     remove build\ before configuring
echo.
exit /b 0

:usage_bad
echo  Usage: build.bat [Release^|Debug] [clean]
echo.
exit /b 2

:fail
echo.
echo  Build failed. Review the messages above.
echo.
exit /b 1
