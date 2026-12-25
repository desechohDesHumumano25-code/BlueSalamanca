@echo off
setlocal
cd /d "%~dp0" || exit /b 1
set "TMP=%CD%"
set "TEMP=%CD%"
"%SystemRoot%\Microsoft.NET\Framework64\v4.0.30319\csc.exe" /nologo /target:winexe /platform:x64 /codepage:65001 /optimize+ /r:Microsoft.Web.WebView2.Core.dll /r:Microsoft.Web.WebView2.WinForms.dll /r:System.Drawing.dll /r:System.Windows.Forms.dll /r:System.Web.Extensions.dll /resource:demo.html,demo.html /out:SalamancaBrowserV3.exe Browser.cs Policy.cs
exit /b %errorlevel%
