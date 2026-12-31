@echo off
setlocal

set CXX=C:\mingw32\bin\g++.exe

if not exist "%CXX%" (
    echo ERROR: 32-bit g++ not found at %CXX%
    echo Extract i686 MinGW-w64 into C:\mingw32
    pause
    exit /b 1
)

echo Target:
"%CXX%" -dumpmachine
echo.

if not exist imgui_tables.cpp (
    echo ERROR: imgui_tables.cpp missing!
    pause
    exit /b 1
)
if not exist imgui_impl_opengl2.cpp (
    echo ERROR: imgui_impl_opengl2.cpp missing!
    pause
    exit /b 1
)

echo Compiling 32-bit cheat.dll...
"%CXX%" -shared -O2 -std=c++17 -static -static-libgcc -static-libstdc++ ^
    main.cpp menu.cpp ^
    imgui.cpp imgui_draw.cpp imgui_tables.cpp imgui_widgets.cpp ^
    imgui_impl_win32.cpp imgui_impl_opengl2.cpp ^
    -o cheat.dll -luser32 -lgdi32 -lopengl32

if %errorlevel% neq 0 (
    echo [ERROR] Build failed!
    pause
    exit /b 1
)

echo.
echo [OK] 32-bit cheat.dll built!
pause