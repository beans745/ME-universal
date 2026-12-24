@echo off
setlocal EnableExtensions
cd /d "%~dp0"
title ME (Pavlov) Injector
chcp 65001 >nul 2>nul
set "PYTHONUTF8=1"
set "PYTHONIOENCODING=utf-8"
set "PATH=%~dp0..\platform-tools;%~dp0platform-tools;%PATH%"

set "PYEXE="
set "PYARGS="

call :try_py py -3
if not defined PYEXE call :try_py py -3.15
if not defined PYEXE call :try_py py -3.14
if not defined PYEXE call :try_py py -3.13
if not defined PYEXE call :try_py py -3.12
if not defined PYEXE call :try_py py -3.11
if not defined PYEXE call :try_py py -3.10
if not defined PYEXE call :try_py python
if not defined PYEXE goto no_frida

%PYEXE% %PYARGS% "%~dp0frida\pavlov_inject.py" %*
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
%1 %2 -c "import lzma, sys; raise SystemExit(0 if sys.version_info >= (3, 7) else 1)" >nul 2>nul
if errorlevel 1 exit /b 0
set "PYEXE=%1"
set "PYARGS=%2"
exit /b 0

:no_frida
echo Python 3.7 or newer was not found in PATH.
echo Install 64-bit Python 3 from python.org and make sure "py -3" or
echo "python" works from Command Prompt. The Frida runtime itself is
echo bundled in this folder (tools\) and is unpacked on first run.
echo.
pause
exit /b 1
