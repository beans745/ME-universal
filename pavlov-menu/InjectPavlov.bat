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
%1 %2 -c "import frida" >nul 2>nul
if errorlevel 1 exit /b 0
set "PYEXE=%1"
set "PYARGS=%2"
exit /b 0

:no_frida
echo Python 3 with the frida module was not found.
echo Install it with:
echo   py -3 -m pip install frida==17.32.1
echo.
echo If you already have another Python with frida installed, make sure
echo "py -3" or "python" points at it from Command Prompt.
echo.
pause
exit /b 1
