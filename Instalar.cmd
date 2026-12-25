@echo off
setlocal
chcp 65001 >nul
cd /d "%~dp0percepcion"
set PYTHONUTF8=1
set PYTHONDONTWRITEBYTECODE=1
set "PYBASE="
call :probar py -3
if not defined PYBASE call :probar py -3.12
if not defined PYBASE call :probar "%LOCALAPPDATA%\Programs\Python\Python312\python.exe"
if not defined PYBASE call :probar python
if not defined PYBASE (
  echo Ningun Python 3.12 o posterior arranca en este equipo. No se instalo nada.
  echo No Python 3.12 or later runs on this PC. Nothing was installed.
  pause
  exit /b 1
)
echo Python que se usara / Python to use: %PYBASE%
echo Descarga unos 820 MB y ocupa unos 1,4 GB, todo dentro de:
echo %~dp0
echo No instala servicios, no pide administrador y no toca tu Python.
echo Si no quieres seguir, cierra esta ventana.
echo.
echo Downloads about 820 MB and uses about 1.4 GB, all inside the folder above.
echo It installs no services, needs no administrator and leaves your Python alone.
echo To stop here, close this window.
pause
%PYBASE% instalar.py
if errorlevel 1 (
  echo NO QUEDO INSTALADO. Copia este texto y abre un issue en el repositorio.
  echo NOT INSTALLED. Copy this text and open an issue in the repository.
  pause
  exit /b 1
)
dotnet --list-runtimes 2>nul | findstr /c:"Microsoft.NETCore.App 10." >nul
if errorlevel 1 (
  echo AVISO: para oir el sonido falta .NET 10. Instalalo con: winget install Microsoft.DotNet.Runtime.10
  echo NOTE: sound needs .NET 10. Install it with: winget install Microsoft.DotNet.Runtime.10
)
pause
exit /b 0

:probar
%* -c "import sys;sys.exit(sys.version_info[:2] not in ((3,12),(3,13),(3,14)))" >nul 2>nul
if "%errorlevel%"=="0" set PYBASE=%*
exit /b 0
