@echo off
rem ---------------------------------------------------------------------------
rem Build a self-contained grdecl_viewer folder for Windows.
rem
rem Prerequisites:
rem   * Release build of the viewer:  cmake --build build\viewer-windows --config Release
rem   * Qt 6.8 x64 with windeployqt (in PATH or QT_DIR set)
rem   * VTK_DIR set to the VTK install prefix (its bin\ contains vtk*.dll)
rem
rem Usage, from the repository root:
rem   scripts\deploy_viewer_windows.cmd [build-dir] [out-dir]
rem
rem Result:
rem   artifacts\GRDECL-Viewer\                      self-contained folder
rem   artifacts\GRDECL-Viewer-1.0.0-win64-portable.zip
rem
rem Then build the installer:
rem   "C:\Program Files (x86)\Inno Setup 6\ISCC.exe" installer\GrdeclViewer.iss
rem ---------------------------------------------------------------------------
setlocal EnableDelayedExpansion
for %%I in ("%~dp0..") do set "ROOT=%%~fI"

set "VERSION=1.0.0"
set "BUILD=%~1"
if "%BUILD%"=="" set "BUILD=%ROOT%\build\viewer-windows"
set "OUT=%~2"
if "%OUT%"=="" set "OUT=%ROOT%\artifacts\GRDECL-Viewer"

if not exist "%BUILD%\Release\grdecl_viewer.exe" (
    echo ERROR: "%BUILD%\Release\grdecl_viewer.exe" not found.
    echo Build it first: cmake --build "%BUILD%" --config Release
    exit /b 1
)

set "WINDEPLOYQT="
if defined QT_DIR if exist "%QT_DIR%\bin\windeployqt.exe" set "WINDEPLOYQT=%QT_DIR%\bin\windeployqt.exe"
if not defined WINDEPLOYQT for /f "delims=" %%I in ('where windeployqt.exe 2^>nul') do if not defined WINDEPLOYQT set "WINDEPLOYQT=%%I"
if not defined WINDEPLOYQT (
    echo ERROR: windeployqt.exe not found. Add Qt bin to PATH or set QT_DIR.
    exit /b 1
)

if exist "%OUT%" rmdir /s /q "%OUT%"
mkdir "%OUT%" || exit /b 1

echo Installing viewer into "%OUT%"...
cmake --install "%BUILD%" --config Release --prefix "%OUT%" || exit /b 1

rem VTK DLLs are not copied by CMake install: they live in the VTK prefix.
if not defined VTK_DIR (
    echo WARNING: VTK_DIR is not set. Copy vtk*.dll from the VTK build manually.
) else (
    if not exist "%VTK_DIR%\bin" (
        echo ERROR: "%VTK_DIR%\bin" not found.
        exit /b 1
    )
    echo Copying VTK runtime from "%VTK_DIR%\bin"...
    copy /y "%VTK_DIR%\bin\vtk*.dll" "%OUT%" >nul || exit /b 1
)

echo Deploying Qt runtime...
"%WINDEPLOYQT%" --release --no-translations --compiler-runtime --dir "%OUT%" "%OUT%\grdecl_viewer.exe" || exit /b 1

if not exist "%OUT%\platforms\qwindows.dll" (
    echo ERROR: platforms\qwindows.dll is missing after windeployqt.
    exit /b 1
)
if not exist "%OUT%\Qt6Widgets.dll" (
    echo ERROR: Qt6Widgets.dll is missing after windeployqt.
    exit /b 1
)

echo Creating portable archive...
if not exist "%ROOT%\artifacts" mkdir "%ROOT%\artifacts"
powershell -NoProfile -ExecutionPolicy Bypass -Command ^
    "Compress-Archive -Path '%OUT%\*' -DestinationPath '%ROOT%\artifacts\GRDECL-Viewer-%VERSION%-win64-portable.zip' -Force" || exit /b 1

echo.
echo Done:
echo   %OUT%
echo   %ROOT%\artifacts\GRDECL-Viewer-%VERSION%-win64-portable.zip
endlocal
