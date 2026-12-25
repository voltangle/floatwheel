@echo off
pushd "%~dp0"
make all %*
set "result=%ERRORLEVEL%"
popd
exit /b %result%
