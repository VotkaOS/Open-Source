@echo off
setlocal
cd /d "%~dp0"
title VotkaOS Build

rem Zig is a single portable compiler for Windows. No WSL or Ubuntu needed.
set "ZIG=zig"
where zig >nul 2>nul
if not errorlevel 1 goto build
if exist "tools\zig\zig.exe" goto local

echo Downloading the Zig compiler once (about 90 MB)...
powershell -NoProfile -ExecutionPolicy Bypass -Command "$ErrorActionPreference='Stop'; $ProgressPreference='SilentlyContinue'; [Net.ServicePointManager]::SecurityProtocol='Tls12'; $i = Invoke-RestMethod https://ziglang.org/download/index.json; $p = $i.'0.15.2'.'x86_64-windows'; New-Item -ItemType Directory -Force tools | Out-Null; Invoke-WebRequest $p.tarball -OutFile tools\zig.zip; if ((Get-FileHash tools\zig.zip -Algorithm SHA256).Hash -ne $p.shasum) { throw 'bad download' }; Expand-Archive tools\zig.zip tools -Force; Move-Item (Get-ChildItem tools -Directory -Filter 'zig-*').FullName tools\zig; Remove-Item tools\zig.zip"
if errorlevel 1 goto fail
:local
set "ZIG=%~dp0tools\zig\zig.exe"

:build
set "T=-target x86-freestanding-none -mcpu=i386"
set "L=-nostdlib -static -Wl,--build-id=none"
"%ZIG%" cc %T% -c boot.s -o boot.o || goto fail
"%ZIG%" cc %T% %L% -T boot.ld boot.o -o boot.elf || goto fail
"%ZIG%" cc %T% -c entry.s -o entry.o || goto fail
"%ZIG%" cc %T% -ffreestanding -fno-builtin -fno-pic -fno-stack-protector -fno-sanitize=undefined -fno-vectorize -fno-slp-vectorize -O2 -c kernel.c -o kernel.o || goto fail
"%ZIG%" cc %T% %L% -T linker.ld entry.o kernel.o -o kernel.elf || goto fail
"%ZIG%" run mkimage.c -lc || goto fail

del *.o *.elf >nul 2>nul
echo.
echo BUILD OK
echo   votkaos.iso   VMware / VirtualBox (CD)
echo   votkaos.img   QEMU or floppy drive
pause
exit /b 0

:fail
echo.
echo BUILD FAILED. Read the messages above.
pause
exit /b 1
