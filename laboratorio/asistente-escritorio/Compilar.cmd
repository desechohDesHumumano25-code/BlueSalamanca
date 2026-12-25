@echo off
setlocal
pushd "%~dp0" || exit /b 1
if not exist "obj\" mkdir "obj" || exit /b 1
set "TEMP=%CD%\obj"
set "TMP=%TEMP%"
if /I not "%VSCMD_ARG_TGT_ARCH%"=="x64" (
  echo Abra el x64 Native Tools Command Prompt for Visual Studio y ejecute Compilar.cmd.
  exit /b 2
)
cl.exe /nologo /EHsc /std:c++20 /utf-8 /W4 /wd4100 /O2 /Zc:__cplusplus /MT /DUNICODE /D_UNICODE /permissive- /Fo"obj\BlueSalamanca.obj" /Fe"BlueSalamanca.exe" BlueSalamanca.cpp /link /SUBSYSTEM:WINDOWS /INCREMENTAL:NO windowscodecs.lib dxgi.lib d3d11.lib user32.lib gdi32.lib ole32.lib oleaut32.lib oleacc.lib advapi32.lib uuid.lib uiautomationcore.lib windowsapp.lib sapi.lib shell32.lib
exit /b %errorlevel%
