# Builds the UI preview ROM and screenshots it in mGBA (out\preview\scene*.png).
param([string]$Cover = '')  # optional .cov to show instead of the synthetic one
$ErrorActionPreference = 'Stop'
# needs build\image_theme.bin (run build.ps1 in the project root first)
$here = $PSScriptRoot
$root = Resolve-Path "$here\..\.."
$out = "$root\out\preview"
New-Item -ItemType Directory -Force $out | Out-Null
$bash = 'C:\devkitPro\msys2\usr\bin\bash.exe'
function To-Unix($p) { '/' + $p.Substring(0,1).ToLower() + ($p.Substring(2) -replace '\\','/') }
$u = To-Unix "$root"
$o = To-Unix $out
$coverArgs = @("$here\make_cover.py", "$here\test_cover.h")
if ($Cover) { $coverArgs += $Cover }
python @coverArgs
if ($LASTEXITCODE -ne 0) { throw "cover generation failed" }
$env:MSYSTEM = 'MSYS'
& $bash -lc @"
set -e
export DEVKITPRO=/opt/devkitpro DEVKITARM=/opt/devkitpro/devkitARM
export PATH=`$DEVKITARM/bin:`$DEVKITPRO/tools/bin:`$PATH
cd '$u/tools/ui_preview'
arm-none-eabi-gcc -mthumb -mthumb-interwork -mcpu=arm7tdmi -Os -Wall -specs=gba.specs \
  -I. -I'$u/source' -I'$u/source/ff15' -I`$DEVKITPRO/libgba/include \
  main.c '$u/source/ui_browser.c' '$u/source/draw.c' '$u/source/ui_settings.c' '$u/source/ui_dialog.c' '$u/source/showcht.c' '$u/source/ui_library.c' \
  '$u/source/lang.c' \
  -L`$DEVKITPRO/libgba/lib -lgba -o '$o/preview.elf'
arm-none-eabi-objcopy -O binary '$o/preview.elf' '$o/preview.gba'
gbafix '$o/preview.gba' > /dev/null
"@
if ($LASTEXITCODE -ne 0) { throw "preview build failed" }

# the settings/help backgrounds and colors come from image.bin at 0x08100000
$theme = "$root\build\image_theme.bin"
if (-not (Test-Path $theme)) { throw "build\image_theme.bin missing: run build.ps1 first" }
$rom = [IO.File]::ReadAllBytes("$out\preview.gba")
if ($rom.Length -gt 0x100000) { throw "preview ROM is over 1 MB" }
$img = [IO.File]::ReadAllBytes($theme)
$full = New-Object byte[] (0x100000 + $img.Length)
for ($i = $rom.Length; $i -lt 0x100000; $i++) { $full[$i] = 0xFF }
[Array]::Copy($rom, $full, $rom.Length)
[Array]::Copy($img, 0, $full, 0x100000, $img.Length)
[IO.File]::WriteAllBytes("$out\preview.gba", $full)

Remove-Item "$out\scene*" -ErrorAction SilentlyContinue
$gdbcmds = "$out\dump.gdb"
$lines = @('set pagination off', 'target remote 127.0.0.1:2345', 'break scene_ready')
foreach ($n in 1..20) { $lines += 'continue'; $lines += "dump binary memory $($out -replace '\\','/')/scene$n.bin 0x06000000 0x06012C00" }
$lines += 'kill'; $lines += 'quit'
$lines | Set-Content -Encoding ascii $gdbcmds
$p = Start-Process "C:\Program Files\mGBA\mGBA.exe" -ArgumentList "-g `"$out\preview.gba`"" -PassThru
Start-Sleep -Seconds 4
& $bash -lc "/opt/devkitpro/devkitARM/bin/arm-none-eabi-gdb -q -batch -x '$o/dump.gdb' '$o/preview.elf'" | Out-Null
if (-not $p.HasExited) { Stop-Process $p -Force }
python "$here\dump_vram.py" (Get-ChildItem "$out\scene*.bin").FullName
Get-ChildItem "$out\scene*.png" | Select-Object Name, Length
