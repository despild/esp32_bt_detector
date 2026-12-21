param(
    [ValidateSet('esp32c3', 'esp32', 'display', 'mini', 'cam')]
    [string]$Board = 'esp32c3',
    [switch]$Setup,
    [switch]$Upload,
    [string]$Port,
    [string]$Cli
)
$ErrorActionPreference = 'Stop'
$root = Split-Path $PSScriptRoot -Parent
$local = Join-Path $root '.tools/arduino'
$config = Join-Path $root '.tools/arduino-cli.yaml'
if (!$Cli) {
    $candidates = @(
        'arduino-cli',
        "$env:LOCALAPPDATA/Programs/Arduino IDE/resources/app/lib/backend/resources/arduino-cli.exe",
        "$env:ProgramFiles/Arduino IDE/resources/app/lib/backend/resources/arduino-cli.exe"
    )
    foreach ($path in $candidates) {
        if (Get-Command $path -ErrorAction SilentlyContinue) { $Cli = $path; break }
    }
}
if (!$Cli) { throw 'Install Arduino CLI, or specify -Cli PATH.' }
if ($Setup) {
    New-Item -ItemType Directory -Force "$local/data", "$local/downloads", "$local/user" | Out-Null
    if (!(Test-Path -LiteralPath $config)) {
        $base = $local.Replace('\', '/')
        @"
board_manager:
  additional_urls:
    - https://espressif.github.io/arduino-esp32/package_esp32_index.json
directories:
  data: $base/data
  downloads: $base/downloads
  user: $base/user
"@ | Set-Content -LiteralPath $config -Encoding utf8
    }
}
if (!(Test-Path -LiteralPath $config)) { throw 'First run ./tools/local.ps1 -Setup' }

# A short package root keeps the ESP32 2.x GCC argument list below the Windows limit.
$drive = @('T:', 'U:', 'V:', 'W:', 'X:', 'Y:', 'Z:') |
    Where-Object { !(Test-Path "$_\") } | Select-Object -First 1
if (!$drive) { throw 'No available drive between T: and Z:.' }
$oldData = $env:ARDUINO_DIRECTORIES_DATA
$oldDownloads = $env:ARDUINO_DIRECTORIES_DOWNLOADS
$oldUser = $env:ARDUINO_DIRECTORIES_USER
subst.exe $drive $local
if ($LASTEXITCODE) { throw 'Cannot create temporary drive.' }
try {
    $env:ARDUINO_DIRECTORIES_DATA = "$drive\data"
    $env:ARDUINO_DIRECTORIES_DOWNLOADS = "$drive\downloads"
    $env:ARDUINO_DIRECTORIES_USER = "$drive\user"
    if ($Setup) {
        & $Cli --config-file $config core update-index
        if ($LASTEXITCODE) { throw 'Cannot update the board index.' }
        & $Cli --config-file $config lib update-index
        if ($LASTEXITCODE) { throw 'Cannot update the library index.' }
        & $Cli --config-file $config core install 'esp32:esp32@2.0.17'
        if ($LASTEXITCODE) { throw 'Cannot install ESP32 core.' }
        & $Cli --config-file $config lib install 'U8g2@2.36.5'
        if ($LASTEXITCODE) { throw 'Cannot install U8g2.' }
    } else {
        & "$PSScriptRoot/build.ps1" -Cli $Cli -Config $config -Board $Board -Port $Port -Upload:$Upload
    }
} finally {
    $env:ARDUINO_DIRECTORIES_DATA = $oldData
    $env:ARDUINO_DIRECTORIES_DOWNLOADS = $oldDownloads
    $env:ARDUINO_DIRECTORIES_USER = $oldUser
    subst.exe $drive /D
}
