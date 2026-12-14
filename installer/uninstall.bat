@echo off
setlocal
set "mco_ps=%SystemRoot%\System32\WindowsPowerShell\v1.0\powershell.exe"
if exist "%SystemRoot%\Sysnative\WindowsPowerShell\v1.0\powershell.exe" set "mco_ps=%SystemRoot%\Sysnative\WindowsPowerShell\v1.0\powershell.exe"
"%mco_ps%" -NoLogo -NoProfile -ExecutionPolicy Bypass -File "%~dp0manage.ps1" -Action Uninstall %*
exit /b %errorlevel%
