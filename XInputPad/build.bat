@echo off
rem Compila el plugin y lo copia a la carpeta scripts del juego
cd /d "%~dp0"
C:\MinGW\bin\gcc -O2 -Wall -shared -s -o SniperElite.XInputPad.asi xinputpad.c -static-libgcc || exit /b 1
copy /y SniperElite.XInputPad.asi "..\..\scripts\" >nul && echo Instalado en scripts\
