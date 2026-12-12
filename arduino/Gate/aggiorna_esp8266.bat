@echo off
setlocal
cd /d "%~dp0"

where py >nul 2>nul
if errorlevel 1 goto use_python
py -3 --version >nul 2>nul
if errorlevel 1 goto use_python
py -3 "%~dp0aggiorna_esp8266.py" %*
set "RESULT=%ERRORLEVEL%"
goto finish

:use_python
where python >nul 2>nul
if errorlevel 1 goto no_python
python --version >nul 2>nul
if errorlevel 1 goto no_python
python "%~dp0aggiorna_esp8266.py" %*
set "RESULT=%ERRORLEVEL%"
goto finish

:no_python
echo Python 3 non trovato. Installa Python 3 e riprova.
set "RESULT=9009"

:finish
echo.
pause
exit /b %RESULT%