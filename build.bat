@echo off
setlocal enabledelayedexpansion

:: Gather all .c files in src and in module subfolders (src\<module>\<module>.c)
set SOURCES=
set INCLUDES=-Isrc
for %%f in (src\*.c) do (
    set SOURCES=!SOURCES! "%%f"
)
for /d %%d in (src\*) do (
    if exist "%%d\include" set INCLUDES=!INCLUDES! -I"%%d\include"
    for %%f in ("%%d\*.c") do (
        set SOURCES=!SOURCES! "%%f"
    )
)

gcc -std=c11 -Wall -Wextra -Wpedantic !INCLUDES! -o perspecta.exe %SOURCES%

if %errorlevel% neq 0 (
    echo Build failed!
    exit /b %errorlevel%
)

echo Build succeeded: perspecta.exe
