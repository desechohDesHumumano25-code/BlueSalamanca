@echo off
setlocal
cd /d "%~dp0" || exit /b 1
python -B -E -S "%~dp0pruebas.py"
exit /b %errorlevel%