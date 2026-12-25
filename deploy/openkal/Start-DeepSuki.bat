@echo off
setlocal
cd /d "%~dp0"

set "DATA_DIR=%~dp0data"
set "CONFIG_FILE=%DATA_DIR%\config.json"
set "OKRUN=%~dp0okrun.exe"
set "BUNDLE=%~dp0qqnt_onebot.okb"

if not exist "%DATA_DIR%" mkdir "%DATA_DIR%"

if not exist "%OKRUN%" (
  echo [error] Missing okrun.exe in "%~dp0"
  pause
  exit /b 1
)
if not exist "%BUNDLE%" (
  echo [error] Missing qqnt_onebot.okb in "%~dp0"
  pause
  exit /b 1
)

if not exist "%CONFIG_FILE%" (
  echo [init] Creating default config at "%CONFIG_FILE%"
  "%OKRUN%" "%BUNDLE%" --init-config "%CONFIG_FILE%"
  if errorlevel 1 (
    echo [error] Failed to initialize config.
    pause
    exit /b 1
  )
)

echo [start] Starting DeepSukiQQNT (OpenKal)...
start "" "http://127.0.0.1:6099"
"%OKRUN%" "%BUNDLE%" --config "%CONFIG_FILE%" %*
endlocal
