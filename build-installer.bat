@echo off
setlocal EnableExtensions
pushd "%~dp0" || goto :failure

rem Prefer a regular PlatformIO installation. The last fallback supports this
rem workstation's temporary PlatformIO module without embedding its user name.
set "PIO_CMD="
where pio >nul 2>&1 && set "PIO_CMD=pio"
if not defined PIO_CMD (
  python -m platformio --version >nul 2>&1 && set "PIO_CMD=python -m platformio"
)
if not defined PIO_CMD (
  if exist "%LOCALAPPDATA%\Temp\opencode\protogen-pio\platformio\__main__.py" (
    set "PYTHONPATH=%LOCALAPPDATA%\Temp\opencode\protogen-pio;%PYTHONPATH%"
    python -m platformio --version >nul 2>&1 && set "PIO_CMD=python -m platformio"
  )
)
if not defined PIO_CMD (
  echo PlatformIO was not found. Install it and make "pio" available on PATH,
  echo or install it with: python -m pip install platformio
  goto :failure
)

for %%E in (esp32dev esp32dev-hub75) do (
  echo Building %%E firmware...
  %PIO_CMD% run -e %%E
  if errorlevel 1 goto :failure
  echo Building %%E LittleFS image...
  %PIO_CMD% run -e %%E -t buildfs
  if errorlevel 1 goto :failure
  for %%F in (bootloader.bin partitions.bin firmware.bin littlefs.bin) do (
    if not exist ".pio\build\%%E\%%F" (
      echo Missing required installer image: %%E\%%F
      goto :failure
    )
  )
)

echo.
echo WS2812B and experimental HUB75 images are ready for http://localhost:3000/Protogen/install.php
echo The installer uses the partition layout in platformio.ini.
popd
pause
exit /b 0

:failure
echo.
echo Build failed. The installer should not be used until this is fixed.
popd
pause
exit /b 1
