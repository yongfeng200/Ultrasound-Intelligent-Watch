param(
    [Parameter(Mandatory = $true)]
    [string]$Toolchain
)
$ErrorActionPreference = 'Stop'
$repo = Split-Path $PSScriptRoot -Parent
$project = Join-Path $repo 'firmware\sonar_tof_fix'
$out = Join-Path $project 'build\TofFix'
New-Item -ItemType Directory -Force -Path $out | Out-Null
$gcc = Join-Path $Toolchain 'loongarch32-linux-gnusf-gcc.exe'
$ld = Join-Path $Toolchain 'loongarch32-linux-gnusf-ld.exe'
$copy = Join-Path $Toolchain 'loongarch32-linux-gnusf-objcopy.exe'
$size = Join-Path $Toolchain 'loongarch32-linux-gnusf-size.exe'
$flags = @('-g','-std=gnu99','-O2','-ffunction-sections','-fdata-sections','-fno-builtin','-msingle-float',
           '-I',"$project\UserInc",'-I',"$project\include")
$files = Get-ChildItem -LiteralPath "$project\target","$project\driver","$project\UserSrc" -File |
         Where-Object { $_.Extension -in '.c','.S','.s' } |
         Sort-Object @{Expression={if($_.Name -ceq 'start.S'){0}elseif($_.Name -ceq 'sonar.S'){1}elseif($_.Name -eq 'main.c'){2}else{3}}},FullName
$objects = @()
foreach ($file in $files) {
    $obj = Join-Path $out ($file.Directory.Name + '_' + $file.BaseName + '.o')
    & $gcc @flags -c $file.FullName -o $obj
    if ($LASTEXITCODE -ne 0) { throw "Compile failed: $($file.FullName)" }
    $objects += $obj
}
$elf = Join-Path $out 'sonar_tof_fix.elf'
& $ld -G 0 -static -Ttext 0x1c000000 --gc-sections -T "$project\ld.script" @objects -o $elf -Map "$out\sonar_tof_fix.map"
if ($LASTEXITCODE -ne 0) { throw 'Link failed' }
& $copy -O binary $elf "$out\sonar_tof_fix.bin"
if ($LASTEXITCODE -ne 0) { throw 'Binary conversion failed' }
& $copy -O ihex $elf "$out\sonar_tof_fix.hex"
if ($LASTEXITCODE -ne 0) { throw 'Hex conversion failed' }
& $size $elf
Get-FileHash "$out\sonar_tof_fix.bin" -Algorithm SHA256
