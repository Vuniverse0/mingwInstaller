@echo off
call "%~dp0scripts\build.bat" release
if not defined CI pause
