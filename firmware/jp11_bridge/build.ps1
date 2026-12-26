param([string]$Toolchain)
$ErrorActionPreference = 'Stop'
$root = Split-Path (Split-Path $PSScriptRoot -Parent) -Parent
$sdk = @(Get-ChildItem -Path "$root\LS1D-DEV-005-*\demo-window\demo-window\28.sonar_meter" -Directory)
if ($sdk.Count -ne 1) { throw 'Expected one 28.sonar_meter SDK. Check sparse checkout.' }
$sdk = $sdk[0].FullName
if (!$Toolchain) { $Toolchain = "$sdk\..\..\la32-tool\bin" }
$tools = Join-Path (Resolve-Path -LiteralPath $Toolchain).Path 'loongarch32-linux-gnusf-'
$out = Join-Path $PSScriptRoot 'build'
New-Item -ItemType Directory -Force -Path $out | Out-Null

function Invoke-BridgeTool([string]$Name, [string[]]$Parameters) {
    & ($tools + $Name + '.exe') @Parameters
    if ($LASTEXITCODE -ne 0) { throw "$Name failed ($LASTEXITCODE)" }
}

$flags = @('-std=gnu99', '-O2', '-fno-builtin', '-ffunction-sections', '-fdata-sections',
           '-msingle-float', '-isystem', "$sdk\include")
# Link startup first. Only the four peripheral drivers are shared with the meter.
$sources = @("$sdk\target\start.S", "$sdk\driver\ls1d_std_clock.c",
             "$sdk\driver\ls1d_std_gpio.c", "$sdk\driver\ls1d_std_uart.c",
             "$sdk\driver\ls1d_std_wdg.c", "$PSScriptRoot\vectors.c",
             "$PSScriptRoot\bridge.c", "$PSScriptRoot\main.c")
$objects = @()
foreach ($source in $sources) {
    $obj = Join-Path $out ([IO.Path]::GetFileNameWithoutExtension($source) + '.o')
    $opts = $flags
    if ((Split-Path $source -Parent) -eq $PSScriptRoot) {
        $opts += @('-Wall','-Wextra','-Werror')
    }
    Invoke-BridgeTool 'gcc' ($opts + @('-c', $source, '-o', $obj))
    $objects += $obj
}
$image = Join-Path $out 'jp11_bridge'
Invoke-BridgeTool 'ld' (@('-G','0','-static','-Ttext','0x1c000000','--gc-sections',
    '-T',"$sdk\ld.script") + $objects + @('-o',"$image.elf",'-Map',"$image.map"))
Invoke-BridgeTool 'objcopy' @('-O','binary',"$image.elf","$image.bin")
Invoke-BridgeTool 'objcopy' @('-O','ihex',"$image.elf","$image.hex")
Invoke-BridgeTool 'size' @("$image.elf")
if ((Get-Item "$image.bin").Length -gt 0x10000) { throw 'Image overlaps the 28 meter log area.' }
Get-FileHash -Algorithm SHA256 "$image.bin"
