@echo off
setlocal
set "PROJECT_DIR=%~dp0"
for %%I in ("%PROJECT_DIR%..\..\..") do set "OPEN_SDK_ROOT=%%~fI"
set "OPEN_SDK_PYTHON=%OPEN_SDK_ROOT%\.venv\Scripts\python.exe"

if not exist "%OPEN_SDK_PYTHON%" (
    echo Error: Project Python environment not found:
    echo        %OPEN_SDK_PYTHON%
    echo Run export.bat from the TuyaOpen root first.
    pause
    exit /b 1
)

set "PATH=%OPEN_SDK_ROOT%\.venv\Scripts;C:\Program Files (x86)\GnuWin32\bin;%PATH%"
cd /d "%PROJECT_DIR%"
"%OPEN_SDK_PYTHON%" "%OPEN_SDK_ROOT%\tos.py" build
set "BUILD_EXIT=%ERRORLEVEL%"
pause
exit /b %BUILD_EXIT%
