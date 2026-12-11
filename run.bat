@echo off
title Student Grading System
echo Compiling...
gcc server.c -o server.exe -lws2_32
if errorlevel 1 (
    echo.
    echo Compile failed. Make sure gcc ^(MinGW / Code::Blocks / Dev-C++^) is installed.
    pause
    exit /b
)
start "" http://localhost:8080
server.exe
pause
