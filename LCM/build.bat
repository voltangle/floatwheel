@echo off
setlocal
set "LCM_DIR=%~dp0"

for %%T in (ADV2 ADV-P42A ADV-DG40 GTV PintV XRV) do (
    echo === Building %%T ===
    make -C "%LCM_DIR%" TARGET=%%T all
    if errorlevel 1 exit /b 1
)

endlocal
