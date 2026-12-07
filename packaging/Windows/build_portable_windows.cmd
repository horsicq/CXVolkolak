@echo off
setlocal EnableExtensions
rem Usage: build_portable_windows.cmd x64 [build-directory]
set "platform=%~1"
if not defined platform set "platform=x64"
if /I not "%platform%"=="x64" if /I not "%platform%"=="Win32" if /I not "%platform%"=="ARM64" exit /b 2
set "package_build=%~2"
if not defined package_build set "package_build=%TEMP%\CXVolkolak-portable-%platform%"
for %%I in ("%~dp0..\..") do set "project=%%~fI"
cmake -S "%project%" -B "%package_build%" -G "Visual Studio 17 2022" -A "%platform%" -DBUILD_TESTING=OFF
if errorlevel 1 exit /b %errorlevel%
cmake --build "%package_build%" --config Release --parallel
if errorlevel 1 exit /b %errorlevel%
cpack --config "%package_build%\CPackConfig.cmake" -C Release -B "%package_build%\release"
