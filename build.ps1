# Builds the kernel and packs out\ezkernelnew.bin, ready to copy to the SD card.
# Usage:  .\build.ps1          (build)
#         .\build.ps1 clean    (remove build files)
$ErrorActionPreference = 'Stop'
$root = $PSScriptRoot
$bash = 'C:\devkitPro\msys2\usr\bin\bash.exe'
if (-not (Test-Path $bash)) { throw "devkitPro not found at C:\devkitPro" }

$unixRoot = '/' + $root.Substring(0,1).ToLower() + ($root.Substring(2) -replace '\\','/')
$target = if ($args.Count -gt 0) { $args[0] } else { '' }
$env:MSYSTEM = 'MSYS'
& $bash -lc "cd '$unixRoot' && export DEVKITPRO=/opt/devkitpro DEVKITARM=/opt/devkitpro/devkitARM LIBGBA=/opt/devkitpro/libgba && export PATH=`$DEVKITARM/bin:`$DEVKITPRO/tools/bin:`$PATH && make $target"
if ($LASTEXITCODE -ne 0) { throw "make failed" }
if ($target -eq 'clean') { exit 0 }

# Restyle the stock screens (writes build\image_theme.bin; image.bin itself is left as is)
python "$root\tools\theme\make_theme.py" "$root\image.bin" "$root\build\image_theme.bin"
if ($LASTEXITCODE -ne 0) { throw "theme failed" }

python "$root\tools\pack_kernel.py" "$root\omega-de-kernel-main.gba" "$root\build\image_theme.bin"
if ($LASTEXITCODE -ne 0) { throw "packing failed" }
