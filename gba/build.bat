@echo off
rem Builds pinball.gba. Needs Python with Pillow and the Arm GNU Toolchain (winget: Arm.ArmGnuToolchain).
setlocal
cd /d "%~dp0"
set CC=arm-none-eabi-gcc
where %CC% >nul 2>nul && goto found
for /d %%d in ("%ProgramFiles(x86)%\Arm GNU Toolchain arm-none-eabi\*" "%ProgramFiles%\Arm GNU Toolchain arm-none-eabi\*") do set "PATH=%%~d\bin;%PATH%"
where %CC% >nul 2>nul && goto found
echo arm-none-eabi-gcc not found
exit /b 1

:found
if not exist build mkdir build
set FLAGS=-mcpu=arm7tdmi -mthumb-interwork -O2 -std=gnu11 -Wall -Wextra -ffreestanding -fno-strict-aliasing
python tools\gen_assets.py || exit /b 1
python tools\gen_title.py || exit /b 1
%CC% -c src\crt0.s -o build\crt0.o || exit /b 1
%CC% %FLAGS% -marm -c src\game.c -o build\game.o || exit /b 1
for %%f in (main scores sound assets title) do %CC% %FLAGS% -mthumb -c src\%%f.c -o build\%%f.o || exit /b 1
%CC% -mcpu=arm7tdmi -mthumb-interwork -nostartfiles -T gba.ld -Wl,-Map,build\pinball.map build\crt0.o build\game.o build\main.o build\scores.o build\sound.o build\assets.o build\title.o -lgcc -o build\pinball.elf || exit /b 1
arm-none-eabi-objcopy -O binary build\pinball.elf pinball.gba || exit /b 1
python tools\fix_header.py pinball.gba || exit /b 1
