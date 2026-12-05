@echo off
rem ================================================================
rem  LVGL PC Simulator - double click me to build
rem  First build takes 2-4 minutes (225 files).
rem  After that, editing ui.c only rebuilds 1 file.
rem
rem  Usage:
rem    build.bat            incremental build
rem    build.bat -Clean     full rebuild (needed after editing lv_conf.h)
rem    build.bat -Run       build then launch
rem ================================================================
powershell -NoProfile -ExecutionPolicy Bypass -File "%~dp0build.ps1" %*
echo.
pause
