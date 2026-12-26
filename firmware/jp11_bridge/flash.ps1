param([string]$OpenOcdBin, [switch]$Program)
$ErrorActionPreference = 'Stop'
if (!$OpenOcdBin) {
    $root = Split-Path (Split-Path $PSScriptRoot -Parent) -Parent
    $dirs = @(Get-ChildItem -Path "$root\LS1D-DEV-005-*\demo-window\openocd\bin" -Directory)
    if ($dirs.Count -ne 1) { throw 'Specify -OpenOcdBin with the LS1D100 OpenOCD bin directory.' }
    $OpenOcdBin = $dirs[0].FullName
}
$OpenOcdBin = (Resolve-Path -LiteralPath $OpenOcdBin).Path
foreach ($file in @('openocd.exe', 'la-link.cfg', 'ls1d100.cfg')) {
    if (!(Test-Path -LiteralPath (Join-Path $OpenOcdBin $file) -PathType Leaf)) {
        throw "Missing $file in $OpenOcdBin"
    }
}
$bin = Get-Item -LiteralPath "$PSScriptRoot\build\jp11_bridge.bin"
if (!$bin.Length -or $bin.Length -gt 0x10000) { throw 'Invalid bridge image size.' }
Write-Host ("LS1D100 JP11 bridge: {0} bytes at 0x1f000000, SHA256 {1}" -f $bin.Length, (Get-FileHash -LiteralPath $bin.FullName).Hash)
if (!$Program) {
    Write-Host 'Dry run only. No device accessed. -Program overwrites the black board firmware.'
    return
}
# Resolve image relative to the build directory so the Tcl command uses ASCII only.
Push-Location -LiteralPath $bin.DirectoryName
try {
    & "$OpenOcdBin\openocd.exe" -f "$OpenOcdBin\la-link.cfg" -f "$OpenOcdBin\ls1d100.cfg" -c 'program jp11_bridge.bin 0x1f000000 verify reset exit'
    if ($LASTEXITCODE -ne 0) { throw "OpenOCD failed ($LASTEXITCODE)" }
} finally {
    Pop-Location
}
