@echo off
setlocal EnableExtensions
cd /d "%~dp0"
title ME universal Connect Headset
set "PATH=%~dp0platform-tools;%PATH%"

set "PYEXE="
set "PYARGS="

rem Prefer the py launcher (same Python detection as InjectMenu.bat).
call :try_py py -3
if not defined PYEXE call :try_py py -3.10
if not defined PYEXE call :try_py py -3.11
if not defined PYEXE call :try_py py -3.12
if not defined PYEXE call :try_py py -3.13
if not defined PYEXE call :try_py py -3.14
if not defined PYEXE call :try_py py -3.15
if not defined PYEXE call :try_py python
if not defined PYEXE goto no_python

%PYEXE% %PYARGS% "%~dp0tools\connect_headset.py" %*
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
%1 %2 -c "import sys; raise SystemExit(0 if sys.version_info >= (3, 7) else 1)" >nul 2>nul
if errorlevel 1 exit /b 0
set "PYEXE=%1"
set "PYARGS=%2"
exit /b 0

:no_python
echo Python 3.7 or newer was not found in PATH.
echo Install 64-bit Python 3 and make sure "py -3" or "python" works from Command Prompt.
echo.
pause
exit /b 1
