@echo off
call "%~dp0scripts\build.bat" debug
if not defined CI pause
