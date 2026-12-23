@echo off
rem Compila el plugin y lo instala en scripts (si el juego esta abierto, renombra el cargado)
cd /d "%~dp0"
C:\MinGW\bin\gcc -O2 -Wall -shared -s -o SniperElite.XInputPad.asi xinputpad.c -static-libgcc -lgdi32 -luser32 || exit /b 1
if not exist "..\..\scripts" exit /b 0
if exist "..\..\scripts\SniperElite.XInputPad.asi" move /y "..\..\scripts\SniperElite.XInputPad.asi" "..\..\scripts\SniperElite.XInputPad.asi.anterior" >nul
copy /y SniperElite.XInputPad.asi "..\..\scripts\" >nul && echo Instalado en scripts\
