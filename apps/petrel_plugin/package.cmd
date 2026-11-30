@echo off
rem ---------------------------------------------------------------------------
rem Build and package GrdeclPlugin.pip.
rem
rem Run from an elevated VS Developer Command Prompt (x64), with Petrel closed:
rem
rem   C:\work\grdecl\apps\petrel_plugin\package.cmd
rem
rem Why remove Extensions\GrdeclPlugin: PluginPackager.exe refuses to pack
rem a build if an older, different copy of the same DLL is already installed
rem in Extensions. After packing, install with apps\petrel_plugin\install_plugin.ps1.
rem ---------------------------------------------------------------------------
setlocal
for %%I in ("%~dp0..\..") do set "ROOT=%%~fI"
set "PETREL=C:\Program Files\Schlumberger\Petrel 2018"
set "OUT=%ROOT%\apps\petrel_plugin\GrdeclPlugin\bin\x64\Release"

if not exist "%PETREL%\Petrel.exe" (
    echo ERROR: "%PETREL%\Petrel.exe" not found
    exit /b 1
)

if exist "%PETREL%\Extensions\GrdeclPlugin" (
    echo Removing old installed copy...
    rmdir /S /Q "%PETREL%\Extensions\GrdeclPlugin"
    if exist "%PETREL%\Extensions\GrdeclPlugin" (
        echo ERROR: cannot remove "%PETREL%\Extensions\GrdeclPlugin".
        echo Run as administrator and close Petrel.
        exit /b 1
    )
)

echo Building GrdeclPlugin.dll...
msbuild "%ROOT%\apps\petrel_plugin\GrdeclPlugin\GrdeclPlugin.csproj" /p:Configuration=Release /p:Platform=x64 /p:OceanBuild=true /v:m
if errorlevel 1 exit /b 1

if not exist "%OUT%\GrdeclPlugin" mkdir "%OUT%\GrdeclPlugin"
copy /Y "%OUT%\GrdeclPlugin.dll" "%OUT%\GrdeclPlugin\" >nul
if errorlevel 1 exit /b 1
copy /Y "%ROOT%\build-win\Release\grdecl_core.dll" "%OUT%\GrdeclPlugin\" >nul
if errorlevel 1 (
    echo ERROR: "%ROOT%\build-win\Release\grdecl_core.dll" not found.
    echo Build the core first: cmake --build build-win --config Release --target grdecl_core_shared
    exit /b 1
)

echo Packing GrdeclPlugin.pip...
"%PETREL%\PluginPackager.exe" /p "%OUT%\GrdeclPlugin\GrdeclPlugin.dll" "%OUT%\GrdeclPlugin.pip" "%PETREL%\Petrel.exe"
if errorlevel 1 exit /b 1

echo.
echo Done: %OUT%\GrdeclPlugin.pip
echo Install: powershell -ExecutionPolicy Bypass -File "%ROOT%\apps\petrel_plugin\install_plugin.ps1"
