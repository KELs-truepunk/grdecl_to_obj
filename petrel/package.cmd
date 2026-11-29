@echo off
rem ---------------------------------------------------------------------------
rem Сборка и упаковка GrdeclPlugin.pip.
rem
rem Запускать из консоли администратора (VS Developer Command Prompt x64),
rem Petrel должен быть закрыт:
rem
rem   C:\work\grdecl\petrel\package.cmd
rem
rem Почему удаляем Extensions\GrdeclPlugin: PluginPackager.exe отказывается
rem упаковывать сборку, если в Extensions уже лежит такая же, но другая DLL.
rem После упаковки установи пакет: petrel\install_plugin.ps1
rem ---------------------------------------------------------------------------
setlocal
for %%I in ("%~dp0..") do set "ROOT=%%~fI"
set "PETREL=C:\Program Files\Schlumberger\Petrel 2018"
set "OUT=%ROOT%\petrel\GrdeclPlugin\bin\x64\Release"

if not exist "%PETREL%\Petrel.exe" (
    echo ОШИБКА: не найден "%PETREL%\Petrel.exe"
    exit /b 1
)

if exist "%PETREL%\Extensions\GrdeclPlugin" (
    echo Удаляю старую установленную копию...
    rmdir /S /Q "%PETREL%\Extensions\GrdeclPlugin"
    if exist "%PETREL%\Extensions\GrdeclPlugin" (
        echo ОШИБКА: не удалось удалить "%PETREL%\Extensions\GrdeclPlugin".
        echo Запусти консоль от администратора и закрой Petrel.
        exit /b 1
    )
)

echo Сборка GrdeclPlugin.dll...
msbuild "%ROOT%\petrel\GrdeclPlugin\GrdeclPlugin.csproj" /p:Configuration=Release /p:Platform=x64 /p:OceanBuild=true /v:m
if errorlevel 1 exit /b 1

if not exist "%OUT%\GrdeclPlugin" mkdir "%OUT%\GrdeclPlugin"
copy /Y "%OUT%\GrdeclPlugin.dll" "%OUT%\GrdeclPlugin\" >nul
if errorlevel 1 exit /b 1
copy /Y "%ROOT%\build-win\Release\grdecl_core.dll" "%OUT%\GrdeclPlugin\" >nul
if errorlevel 1 (
    echo ОШИБКА: нет "%ROOT%\build-win\Release\grdecl_core.dll".
    echo Сначала собери ядро: cmake --build build-win --config Release --target grdecl_core_shared
    exit /b 1
)

echo Упаковка GrdeclPlugin.pip...
"%PETREL%\PluginPackager.exe" /p "%OUT%\GrdeclPlugin\GrdeclPlugin.dll" "%OUT%\GrdeclPlugin.pip" "%PETREL%\Petrel.exe"
if errorlevel 1 exit /b 1

echo.
echo Готово: %OUT%\GrdeclPlugin.pip
echo Теперь установи: powershell -ExecutionPolicy Bypass -File "%ROOT%\petrel\install_plugin.ps1"
