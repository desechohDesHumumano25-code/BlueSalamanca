@echo off
cd /d "%~dp0"
"%~dp0SalamancaPunteroL0_3.exe" --self-test
exit /b %errorlevel%