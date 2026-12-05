@echo off
REM =========================================================================
REM  Sentinel -- DOT to PNG Renderer
REM  Usage: render_dot.bat [input.dot] [output.png]
REM
REM  Requires Graphviz (https://graphviz.org/) installed and on PATH.
REM =========================================================================

if "%1"=="" (
    set INPUT=sentinel_memory.dot
) else (
    set INPUT=%1
)

if "%2"=="" (
    set OUTPUT=%INPUT:.dot=.png%
) else (
    set OUTPUT=%2
)

echo Rendering %INPUT% -^> %OUTPUT%...

where dot >nul 2>&1
if %ERRORLEVEL% NEQ 0 (
    echo ERROR: Graphviz 'dot' not found on PATH.
    echo Install from: https://graphviz.org/download/
    exit /b 1
)

dot -Tpng "%INPUT%" -o "%OUTPUT%"
if %ERRORLEVEL% EQU 0 (
    echo Done! Output: %OUTPUT%
    start "" "%OUTPUT%"
) else (
    echo ERROR: dot failed. Check the .dot file for syntax errors.
    exit /b 1
)
