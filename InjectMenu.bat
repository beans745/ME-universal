@echo off
setlocal EnableExtensions
cd /d "%~dp0"
title ME universal Injector
chcp 65001 >nul 2>nul
set "PYTHONUTF8=1"
set "PYTHONIOENCODING=utf-8"
set "PATH=%~dp0platform-tools;%PATH%"

set "PYEXE="
set "PYARGS="

rem Prefer the py launcher so this uses the same Python as "py" in Command Prompt.
call :try_py py -3
if not defined PYEXE call :try_py py -3.10
if not defined PYEXE call :try_py py -3.11
if not defined PYEXE call :try_py py -3.12
if not defined PYEXE call :try_py py -3.13
if not defined PYEXE call :try_py py -3.14
if not defined PYEXE call :try_py py -3.15
if not defined PYEXE call :try_py python
if not defined PYEXE goto frida_missing

%PYEXE% %PYARGS% "%~dp0tools\universal_injector.py" %*
set "RC=%ERRORLEVEL%"
echo.
if "%RC%"=="0" (
    echo Finished.
) else (
    echo Finished with error code %RC%.
)
echo.
pause
exit /b %RC%

:try_py
if defined PYEXE exit /b 0
where %1 >nul 2>nul
if errorlevel 1 exit /b 0
rem --check uses the same lazy runtime extraction as the injector itself.
%1 %2 "%~dp0tools\universal_injector.py" --check >nul 2>nul
if errorlevel 1 exit /b 0
set "PYEXE=%1"
set "PYARGS=%2"
exit /b 0

:frida_missing
echo Frida runtime failed to load from the bundled tools\vendor runtime.
echo.
echo Diagnostics:
call :diag py -3
call :diag python
echo.
echo Re-extract the FULL ME universal.zip (it contains tools\frida_runtime.json
echo and the compressed Frida archives), or reinstall the runtime with:
echo   py -3 -m pip install --target tools\vendor frida==17.32.1 typing_extensions
echo Python must be 64-bit 3.7 or newer.
echo.
pause
exit /b 1

:diag
where %1 >nul 2>nul
if errorlevel 1 (
    echo   %1 %2 : not found
    exit /b 0
)
echo   %1 %2 :
%1 %2 "%~dp0tools\universal_injector.py" --check 2>&1
exit /b 0
