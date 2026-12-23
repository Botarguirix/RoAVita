@echo off
rem Doble clic: genera el VPK y los datos para la Vita desde tu copia de Steam (tools\convertidor\convertir.py).
setlocal
chcp 65001 >nul <nul
cd /d "%~dp0"
set "PY=work\herramientas\python\tools\python.exe"
if exist "%PY%" goto listo
echo.
echo Rivals of Aether para PS Vita: conversor / converter
echo.
echo Hace falta Python 3.12 (14 MB, de nuget.org, el sitio oficial). Se guarda en work\herramientas; no se instala nada en Windows.
echo Python 3.12 is needed (14 MB, from nuget.org). It is kept in work\herramientas; nothing is installed in Windows.
set "R="
set /p "R=Descargarlo? / Download it? [S/N] "
if /i "%R:~0,1%"=="s" goto baja
if /i "%R:~0,1%"=="y" goto baja
goto fin
:baja
powershell -NoProfile -ExecutionPolicy Bypass -File tools\convertidor\python.ps1
if errorlevel 1 goto fin
:listo
"%PY%" -X utf8 tools\convertidor\preparar.py
if errorlevel 1 goto fin
"%PY%" -X utf8 tools\convertidor\convertir.py %*
:fin
echo.
if not defined SIN_PAUSA pause
