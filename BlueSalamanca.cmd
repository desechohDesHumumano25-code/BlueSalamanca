@echo off
setlocal
chcp 65001 >nul
set PYTHONUTF8=1
set PYTHONDONTWRITEBYTECODE=1
set "PY=%~dp0percepcion\entorno\Scripts\pythonw.exe"
if not exist "%PY%" (
  echo Falta instalar. Abre primero Instalar.cmd
  echo Not installed yet. Open Instalar.cmd first.
  pause
  exit /b 1
)
start "" "%PY%" -B "%~dp0programa\panel.py"
