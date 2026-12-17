@echo off
setlocal
cd /d "%~dp0"

if not exist votkaos.img (
    echo votkaos.img not found next to this file.
    pause
    exit /b 1
)

set "QEMU=%ProgramFiles%\qemu\qemu-system-i386.exe"

if not exist "%QEMU%" (
    where qemu-system-i386 >nul 2>nul
    if not errorlevel 1 (
        set "QEMU=qemu-system-i386"
    ) else (
        echo QEMU not found. Installing with winget...
        winget install -e --id SoftwareFreedomConservancy.QEMU
        set "QEMU=%ProgramFiles%\qemu\qemu-system-i386.exe"
    )
)

if /i not "%QEMU%"=="qemu-system-i386" if not exist "%QEMU%" (
    echo Could not find QEMU. Install it from https://www.qemu.org/download/#windows
    pause
    exit /b 1
)

"%QEMU%" -drive format=raw,file=votkaos.img,if=floppy -boot a -rtc base=localtime
endlocal
