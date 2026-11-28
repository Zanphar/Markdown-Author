@echo off
setlocal EnableExtensions
cd /d "%~dp0"
title Markdown Author - distribution build

echo.
echo  Markdown Author - Windows distribution
echo  ======================================
echo.

set "APP_VERSION="
for /f "tokens=3" %%V in ('findstr /c:"project(MarkdownAuthor VERSION" CMakeLists.txt') do set "APP_VERSION=%%V"
if not defined APP_VERSION (
  echo  [ERROR] Could not read the project version from CMakeLists.txt.
  goto :fail
)
echo  Version: %APP_VERSION%
echo.

where cmake >nul 2>nul
if errorlevel 1 (
  echo  [ERROR] CMake was not found in PATH.
  echo          Install CMake 3.16 or newer, then run dist.bat again.
  goto :fail
)

where mingw32-make >nul 2>nul
if errorlevel 1 (
  echo  [ERROR] mingw32-make was not found in PATH.
  echo          Install MinGW-w64, then run dist.bat again.
  goto :fail
)

set "BUILD_DIR=build-dist"
set "APP_EXE=%BUILD_DIR%\Markdown-Author.exe"
echo  [1/5] Configuring the Release build...
cmake -S . -B "%BUILD_DIR%" -G "MinGW Makefiles" -DCMAKE_BUILD_TYPE=Release
if errorlevel 1 goto :fail

echo  [2/5] Compiling Markdown-Author.exe...
cmake --build "%BUILD_DIR%" --config Release
if errorlevel 1 goto :fail

if not exist "%APP_EXE%" if exist "%BUILD_DIR%\Release\Markdown-Author.exe" set "APP_EXE=%BUILD_DIR%\Release\Markdown-Author.exe"
if not exist "%APP_EXE%" (
  echo  [ERROR] The build finished but Markdown-Author.exe was not found.
  goto :fail
)

set "STAGE_NAME=Markdown-Author-%APP_VERSION%-win64"
rem Each platform writes to its own folder so builds never overwrite each other.
set "DIST_ROOT=dist"
set "DIST_DIR=%DIST_ROOT%\windows"
set "STAGE_ROOT=%BUILD_DIR%\stage"
set "STAGE_DIR=%STAGE_ROOT%\%STAGE_NAME%"
set "ZIP_FILE=%DIST_DIR%\%STAGE_NAME%.zip"
set "SETUP_FILE=%DIST_DIR%\%STAGE_NAME%-setup.exe"
set "STAGE_ABS=%CD%\%STAGE_DIR%"
set "DIST_ABS=%CD%\%DIST_DIR%"

echo  [3/5] Staging the portable distribution...
if exist "%DIST_DIR%" rmdir /s /q "%DIST_DIR%"
if exist "%DIST_DIR%" (
  echo  [ERROR] Could not clear %DIST_DIR%. Close any open files in it.
  goto :fail
)
mkdir "%DIST_DIR%"
if not exist "%DIST_DIR%" (
  echo  [ERROR] Could not create %DIST_DIR%.
  goto :fail
)
if exist "%STAGE_ROOT%" rmdir /s /q "%STAGE_ROOT%"
mkdir "%STAGE_DIR%"
copy /y "%APP_EXE%" "%STAGE_DIR%\Markdown-Author.exe" >nul
if errorlevel 1 goto :fail
copy /y "README.md" "%STAGE_DIR%\README.md" >nul
if errorlevel 1 goto :fail
copy /y "LICENSE" "%STAGE_DIR%\LICENSE" >nul
if errorlevel 1 goto :fail
copy /y "CHANGES.md" "%STAGE_DIR%\CHANGES.md" >nul
if errorlevel 1 goto :fail
copy /y "FILE_ID.DIZ" "%STAGE_DIR%\FILE_ID.DIZ" >nul
if errorlevel 1 goto :fail
xcopy /e /i /q /y "samples" "%STAGE_DIR%\samples" >nul
if errorlevel 1 goto :fail
xcopy /e /i /q /y "docs" "%STAGE_DIR%\docs" >nul
if errorlevel 1 goto :fail

echo  [4/5] Creating the ZIP archive...
powershell -NoProfile -ExecutionPolicy Bypass -Command "Add-Type -AssemblyName System.IO.Compression.FileSystem; [System.IO.Compression.ZipFile]::CreateFromDirectory('%STAGE_ABS%','%CD%\%ZIP_FILE%',[System.IO.Compression.CompressionLevel]::Optimal,$true)"
if errorlevel 1 goto :fail
if not exist "%ZIP_FILE%" (
  echo  [ERROR] The ZIP archive was not created.
  goto :fail
)

echo  [5/5] Compiling the Windows installer...
set "ISCC="
if exist "%LOCALAPPDATA%\Programs\Inno Setup 6\ISCC.exe" set "ISCC=%LOCALAPPDATA%\Programs\Inno Setup 6\ISCC.exe"
if not defined ISCC if exist "%ProgramFiles(x86)%\Inno Setup 6\ISCC.exe" set "ISCC=%ProgramFiles(x86)%\Inno Setup 6\ISCC.exe"
if not defined ISCC if exist "%ProgramFiles%\Inno Setup 6\ISCC.exe" set "ISCC=%ProgramFiles%\Inno Setup 6\ISCC.exe"
if not defined ISCC for /f "delims=" %%I in ('where iscc 2^>nul') do if not defined ISCC set "ISCC=%%I"
if not defined ISCC (
  echo.
  echo  [WARNING] Inno Setup 6 was not found, so the installer was skipped.
  echo            The portable ZIP is ready. Install Inno Setup 6.5.2 or newer:
  echo            https://jrsoftware.org/isdl.php
  set "MISSING_ISCC=1"
  goto :checksums
)

if not exist "installer\Markdown-Author.iss" (
  echo  [ERROR] installer\Markdown-Author.iss is missing.
  goto :fail
)
if not exist "installer\wizard-large.png" call :make_assets
if not exist "installer\wizard-small.png" call :make_assets

"%ISCC%" /Qp /DMyAppVersion=%APP_VERSION% /DMySourceDir="%STAGE_ABS%" /DMyOutputDir="%DIST_ABS%" "installer\Markdown-Author.iss"
if errorlevel 1 goto :fail
if not exist "%SETUP_FILE%" (
  echo  [ERROR] The installer compiler ran but no setup file was produced.
  goto :fail
)

:checksums
echo.
echo  Writing SHA-256 checksums...
set "HASH_FILES='%CD%\%ZIP_FILE%'"
if exist "%SETUP_FILE%" set "HASH_FILES='%CD%\%ZIP_FILE%','%CD%\%SETUP_FILE%'"
powershell -NoProfile -ExecutionPolicy Bypass -Command "$lines = Get-FileHash -Algorithm SHA256 -Path %HASH_FILES% | ForEach-Object { $_.Hash.ToLower() + '  ' + (Split-Path $_.Path -Leaf) }; [IO.File]::WriteAllText('%CD%\%DIST_DIR%\SHA256SUMS.txt', ($lines -join [char]10) + [char]10, [Text.Encoding]::ASCII)"
if errorlevel 1 goto :fail

echo.
echo  Distribution ready:
echo    %ZIP_FILE%
if exist "%SETUP_FILE%" echo    %SETUP_FILE%
echo    %DIST_DIR%\SHA256SUMS.txt
echo.
type "%DIST_DIR%\SHA256SUMS.txt"
echo.
if defined MISSING_ISCC (
  echo  WARNING: the installer was not built because Inno Setup 6 is missing.
  echo.
  exit /b 1
)
echo  Done.
echo.
exit /b 0

:make_assets
echo  Generating installer artwork...
powershell -NoProfile -ExecutionPolicy Bypass -File "scripts\make-installer-assets.ps1"
if errorlevel 1 (
  echo  [ERROR] Could not generate the installer artwork.
  goto :fail
)
exit /b 0

:fail
echo.
echo  Distribution failed. Review the messages above.
echo.
exit /b 1
