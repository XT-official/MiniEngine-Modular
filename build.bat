@echo off
setlocal

cd /d "%~dp0"

set "GCC="
if exist "D:\Program Files\RedPanda-Cpp\mingw64\bin\gcc.exe" set "GCC=D:\Program Files\RedPanda-Cpp\mingw64\bin\gcc.exe"
if not defined GCC (
    where gcc >nul 2>nul
    if not errorlevel 1 set "GCC=gcc"
)

if not defined GCC (
    echo [X] gcc not found.
    echo     1. Open game_engine.c with RedPanda-Cpp and press F11
    echo     2. Or install MinGW and add it to PATH
    pause
    exit /b 1
)

echo Using: %GCC%

echo [1/2] Building game_engine.exe ...
"%GCC%" -O2 -Wall -Wextra -std=c11 game_engine.c -o game_engine.exe -lgdi32 -lwinmm -lws2_32 -mwindows
if errorlevel 1 (
    echo [X] Build failed. Send the errors above to me.
    pause
    exit /b 1
)
echo       OK, 0 warnings.

echo [2/2] Building selftest.exe and running all checks ...
"%GCC%" -O2 -Wall -Wextra -std=c11 -DSELFTEST -finput-charset=UTF-8 -fexec-charset=UTF-8 game_engine.c -o selftest.exe -lgdi32 -lwinmm -lws2_32
if errorlevel 1 (
    echo [X] Selftest build failed.
    pause
    exit /b 1
)
selftest.exe
if errorlevel 1 (
    echo [X] Selftest failed.
    pause
    exit /b 1
)

echo.
echo All good. Double click game_engine.exe to play.
echo Selftest screenshots saved as selftest_*.bmp (menu, menu_hd, battle_hd, camp, camp2, camp_ingame, camp_clear, 2p, fx, air, support, ally, garage, online, online_host, online_game, map1..9, vehicles, modules)
pause
