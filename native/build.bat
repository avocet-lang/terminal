@echo off
setlocal

set ROOT_DIR=%~dp0..
set OUT_DIR=%ROOT_DIR%\native\lib
if not exist "%OUT_DIR%" mkdir "%OUT_DIR%"

where cl >nul 2>nul
if %ERRORLEVEL%==0 (
    cl /nologo /O2 /W4 /LD /MT /I"%ROOT_DIR%\native" "%ROOT_DIR%\native\terminal_native.c" /Fo:"%OUT_DIR%\terminal_native.obj" /Fe:"%OUT_DIR%\terminal_native.dll" /link kernel32.lib user32.lib
    exit /b %ERRORLEVEL%
)

where gcc >nul 2>nul
if %ERRORLEVEL%==0 (
    gcc -std=c11 -O2 -Wall -Wextra -Werror -shared -static-libgcc -I"%ROOT_DIR%\native" "%ROOT_DIR%\native\terminal_native.c" ^
        -o "%OUT_DIR%\terminal_native.dll" ^
        -Xlinker --out-implib -Xlinker "%OUT_DIR%\terminal_native.lib" -lkernel32 -luser32
    exit /b %ERRORLEVEL%
)

echo Error: neither MSVC (cl) nor MinGW (gcc) was found in PATH.
exit /b 1
