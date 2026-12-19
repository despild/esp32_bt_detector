param([string]$Esptool, [string]$BootApp)
$ErrorActionPreference = 'Stop'
$root = Split-Path $PSScriptRoot -Parent
$work = Join-Path $root '.tools'
$kit = Join-Path $work 'kit'
$packages = Join-Path $root '../esp32c3/.tools/arduino-data/packages/esp32'
if (!(Test-Path $packages)) { $packages = Join-Path $env:LOCALAPPDATA 'Arduino15/packages/esp32' }
if (!$Esptool) { $Esptool = "$packages/tools/esptool_py/4.5.1/esptool.exe" }
if (!$BootApp) { $BootApp = "$packages/hardware/esp32/2.0.17/tools/partitions/boot_app0.bin" }
if (!(Test-Path -LiteralPath $BootApp) -or !(Test-Path -LiteralPath $Esptool)) {
    throw 'Supply -Esptool and -BootApp from the Arduino ESP32 2.0.17 package.'
}
$keyHash = (Get-FileHash -LiteralPath "$root/src/pair_local.h").Hash
New-Item -ItemType Directory -Force $kit | Out-Null
$outputs = @()
$checksums = @()
foreach ($role in 'display', 'mini', 'cam') {
    $pair = Get-Item -LiteralPath "$work/$role/BtDetector/src/pair_local.h"
    $base = "$work/$role/firmware/BtDetector.ino"
    if ((Get-FileHash -LiteralPath $pair.FullName).Hash -ne $keyHash -or
        (Get-Item -LiteralPath "$base.bin").LastWriteTimeUtc -lt $pair.LastWriteTimeUtc) {
        throw "Rebuild $role with the same pair_local.h first."
    }
    $chip = 'esp32c3'
    $boot = '0x0'
    if ($role -eq 'cam') { $chip = 'esp32'; $boot = '0x1000' }
    $name = "$role-$chip.bin"
    $file = Join-Path $kit $name
    & $Esptool --chip $chip merge_bin -o $file --flash_mode dio --flash_freq 40m --flash_size 4MB `
        $boot "$base.bootloader.bin" 0x8000 "$base.partitions.bin" 0xe000 $BootApp 0x10000 "$base.bin"
    if ($LASTEXITCODE) { throw "Cannot merge $role." }
    $outputs += $file
    $checksums += "$((Get-FileHash -LiteralPath $file).Hash)  $name"
}
$checksums | Set-Content -Encoding ascii -LiteralPath "$kit/SHA256SUMS.txt"
Copy-Item -LiteralPath "$PSScriptRoot/kit-guide.txt" -Destination "$kit/README.txt" -Force
$outputs += "$kit/README.txt", "$kit/SHA256SUMS.txt"
# Use an explicit allowlist. The working directory can also contain backups.
Compress-Archive -LiteralPath $outputs -DestinationPath "$work/BT-detector-kit.zip" -Force
Write-Host "Private kit written to $work/BT-detector-kit.zip"
