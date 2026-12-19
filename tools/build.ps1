param(
    [switch]$Upload,
    [ValidateSet('esp32c3', 'esp32', 'display', 'mini', 'cam')][string]$Board = 'esp32c3',
    [string]$Port,
    [string]$Cli,
    [string]$Config
)
$ErrorActionPreference = 'Stop'
$root = Split-Path $PSScriptRoot -Parent
$work = Join-Path $root '.tools'
if ($Upload -and !$Port) { throw 'Specify -Port COMx for upload.' }
if (!$Cli) {
    $local = Join-Path $root '../esp32c3/.tools'
    if (Get-Command arduino-cli -ErrorAction SilentlyContinue) {
        $Cli = 'arduino-cli'
    } elseif (Test-Path "$local/arduino-cli/arduino-cli.exe") {
        $Cli = "$local/arduino-cli/arduino-cli.exe"
        if (!$Config) { $Config = "$local/arduino-cli.yaml" }
    } else { throw 'Install Arduino CLI or provide -Cli and -Config.' }
}
$fqbn = 'esp32:esp32:esp32c3:CDCOnBoot=cdc,FlashSize=4M,PartitionScheme=default,FlashMode=dio,FlashFreq=40'
if ($Board -ne 'esp32c3') { $work = Join-Path $work $Board }
if ($Board -eq 'esp32') {
    $fqbn = 'esp32:esp32:esp32:FlashSize=4M,PartitionScheme=huge_app,FlashMode=dio,FlashFreq=40'
} elseif ($Board -eq 'cam') {
    $fqbn = 'esp32:esp32:esp32cam:PartitionScheme=huge_app,FlashMode=dio,FlashFreq=40'
} elseif ($Board -eq 'mini') {
    $fqbn = $fqbn.Replace('PartitionScheme=default', 'PartitionScheme=huge_app')
}
$options = @('--fqbn', $fqbn)
$compileFlags = @()
if ($Board -in @('display', 'cam', 'mini')) {
    & "$PSScriptRoot/init-pair.ps1"
    $role = if ($Board -eq 'display') { 'BTD_DISPLAY' } else { 'BTD_DETECTOR' }
    $compileFlags = @('--build-property', "compiler.cpp.extra_flags=-D$role")
}
if ($Config) { $options += @('--config-file', $Config) }
$sketch = Join-Path $work 'BtDetector'
New-Item -ItemType Directory -Force $sketch, "$work/tmp" | Out-Null
Set-Content -LiteralPath "$sketch/BtDetector.ino" -Value '// See src/main.cpp.'
Copy-Item -LiteralPath "$root/src" -Destination "$sketch" -Recurse -Force
$oldTemp, $oldTmp = $env:TEMP, $env:TMP
try {
    $env:TEMP = $env:TMP = "$work/tmp"
    & $Cli compile @options @compileFlags --build-path "$work/build" --output-dir "$work/firmware" $sketch
    if ($LASTEXITCODE -ne 0) { throw 'Firmware build failed.' }
    if ($Upload) {
        & $Cli upload @options --port $Port --upload-property upload.speed=115200 --input-dir "$work/firmware" $sketch
        if ($LASTEXITCODE -ne 0) { throw 'Upload failed.' }
    }
} finally {
    $env:TEMP, $env:TMP = $oldTemp, $oldTmp
}
