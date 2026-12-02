# Runs each hwtest ROM in mGBA (Qt build, GDB stub), stops when the tests are done and
# prints every result. -Runs 2 runs each ROM twice, to check the save survives a restart.
param([string[]]$Only = @(), [int]$Runs = 1)
$ErrorActionPreference = 'Stop'
$here = $PSScriptRoot
$root = Resolve-Path "$here\..\.."
$out = "$root\out\hwtest"
$bash = 'C:\devkitPro\msys2\usr\bin\bash.exe'
$mgba = 'C:\Program Files\mGBA\mGBA.exe'
function To-Unix($p) { '/' + $p.Substring(0,1).ToLower() + ($p.Substring(2) -replace '\\','/') }
$o = $out -replace '\\','/'   # gdb is a Windows program: C:/... paths
$env:MSYSTEM = 'MSYS'

$roms = Get-ChildItem "$out\hwtest_*.gba"
$Only = $Only | ForEach-Object { $_ -split ',' } | Where-Object { $_ }   # "a,b" via -File arrives as one string
if ($Only.Count) { $roms = $roms | Where-Object { $Only -contains $_.BaseName } }
foreach ($rom in $roms) {
  Remove-Item "$out\$($rom.BaseName).sav" -ErrorAction SilentlyContinue
  for ($run = 1; $run -le $Runs; $run++) {
    $name = "$($rom.BaseName)_run$run"
    $gdb = "$out\$name.gdb"
    @(
      'set pagination off', 'target remote 127.0.0.1:2345', 'break tests_done', 'continue',
      "dump binary memory $o/$name.vram 0x06000000 0x06012C00",
      "dump binary value $o/$name.count n_results",
      "dump binary memory $o/$name.res (char*)&results ((char*)&results)+sizeof(results)",
      'detach', 'quit'
    ) | Set-Content -Encoding ascii $gdb
    $p = Start-Process $mgba -ArgumentList "-g `"$($rom.FullName)`"" -PassThru
    Start-Sleep -Seconds 3
    & $bash -lc "timeout 120 /opt/devkitpro/devkitARM/bin/arm-none-eabi-gdb -q -batch -x '$o/$name.gdb' '$o/hwtest.elf'" | Out-Null
    Start-Sleep -Seconds 2      # let mGBA write the save file
    if (-not $p.HasExited) { $p.CloseMainWindow() | Out-Null; Start-Sleep -Seconds 2 }
    if (-not $p.HasExited) { Stop-Process $p -Force }
    python "$here\show_results.py" "$out\$name"
  }
}
