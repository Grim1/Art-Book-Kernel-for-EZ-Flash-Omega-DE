# Builds the hardware test ROMs into out\hwtest\hwtest_*.gba (copy them to the SD card).
$ErrorActionPreference = 'Stop'
$here = $PSScriptRoot
$root = Resolve-Path "$here\..\.."
$out = "$root\out\hwtest"
New-Item -ItemType Directory -Force $out | Out-Null
$bash = 'C:\devkitPro\msys2\usr\bin\bash.exe'
function To-Unix($p) { '/' + $p.Substring(0,1).ToLower() + ($p.Substring(2) -replace '\\','/') }
$u = To-Unix "$here"
$o = To-Unix $out
$env:MSYSTEM = 'MSYS'
& $bash -lc @"
set -e
export DEVKITPRO=/opt/devkitpro DEVKITARM=/opt/devkitpro/devkitARM
export PATH=`$DEVKITARM/bin:`$DEVKITPRO/tools/bin:`$PATH
cd '$u'
arm-none-eabi-gcc -marm -mthumb-interwork -mcpu=arm7tdmi -O2 -g -Wall -specs=gba.specs \
  -I`$DEVKITPRO/libgba/include main.c t_system.c t_rom.c t_save.c t_rtc.c \
  -L`$DEVKITPRO/libgba/lib -lgba -o '$o/hwtest.elf'
arm-none-eabi-objcopy -O binary '$o/hwtest.elf' '$o/hwtest.bin'
gbafix '$o/hwtest.bin' > /dev/null
"@
if ($LASTEXITCODE -ne 0) { throw "compile failed" }
python "$here\build.py" "$out\hwtest.bin" $out
if ($LASTEXITCODE -ne 0) { throw "making the ROM files failed" }
