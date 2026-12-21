param([switch]$Release, [switch]$CreateKey)
$ErrorActionPreference = 'Stop'
$root = Split-Path $PSScriptRoot -Parent
if (!$env:ANDROID_HOME) { $env:ANDROID_HOME = "$env:LOCALAPPDATA/Android/Sdk" }
if (!$env:JAVA_HOME) {
    $env:JAVA_HOME = Get-ChildItem "$env:ProgramFiles/Android/Android Studio*/jbr" -Directory |
        Select-Object -First 1 -ExpandProperty FullName
}
if (!$env:JAVA_HOME) { throw 'Set JAVA_HOME to a JDK 17 or 21 installation.' }
if ($CreateKey -and !$Release) { throw 'Use -CreateKey only with -Release.' }
Push-Location "$root/android"
try {
    $build = if ($Release) { 'assembleRelease' } else { 'assembleDebug' }
    & ./gradlew.bat testDebugUnitTest lintDebug $build --console=plain
    if ($LASTEXITCODE) { throw 'Android build or checks failed.' }
    if (!$Release) {
        Write-Host "$root/android/app/build/outputs/apk/debug/app-debug.apk"
        return
    }
    $tools = "$env:ANDROID_HOME/build-tools/36.0.0"
    $dir = "$root/.tools/signing"
    $store = "$dir/detector.p12"
    $pass = "$dir/password.txt"
    if ($CreateKey) {
        if ((Test-Path $store) -or (Test-Path $pass)) { throw 'A signing identity already exists.' }
        New-Item -ItemType Directory -Force $dir | Out-Null
        $sid = [Security.Principal.WindowsIdentity]::GetCurrent().User.Value
        & icacls.exe $dir /inheritance:r /grant:r ("*" + $sid + ':(OI)(CI)F') | Out-Null
        if ($LASTEXITCODE) { throw 'Cannot restrict access to the signing directory.' }
        $rng = [Security.Cryptography.RandomNumberGenerator]::Create()
        $bytes = [byte[]]::new(36)
        try { $rng.GetBytes($bytes) } finally { $rng.Dispose() }
        [IO.File]::WriteAllText($pass, [Convert]::ToBase64String($bytes))
        & "$env:JAVA_HOME/bin/keytool.exe" -genkeypair -alias detector -keystore $store -storetype PKCS12 -storepass:file $pass -keyalg RSA -keysize 3072 -validity 10000 -dname 'CN=BT Detector, O=despild'
        if ($LASTEXITCODE) { throw 'Signing key creation failed.' }
    }
    if (!(Test-Path $store) -or !(Test-Path $pass)) {
        throw 'Restore .tools/signing from your private backup. Use -CreateKey only for a new app.'
    }
    $releaseDir = 'app/build/outputs/apk/release'
    $version = (Get-Content "$releaseDir/output-metadata.json" -Raw | ConvertFrom-Json).elements[0].versionName
    $output = New-Item -ItemType Directory -Force "$root/.tools/releases/$version"
    $file = "BT-Detector-$version.apk"
    $apk = Join-Path $output.FullName $file
    & "$tools/apksigner.bat" sign --ks $store --ks-key-alias detector --ks-pass "file:$pass" --v4-signing-enabled false --out $apk "$releaseDir/app-release-unsigned.apk"
    if ($LASTEXITCODE) { throw 'Signing failed.' }
    & "$tools/apksigner.bat" verify --verbose --print-certs $apk
    if ($LASTEXITCODE) { throw 'Invalid APK signature.' }
    & "$tools/zipalign.exe" -c 4 $apk
    if ($LASTEXITCODE) { throw 'Invalid APK alignment.' }
    $hash = (Get-FileHash -LiteralPath $apk -Algorithm SHA256).Hash.ToLowerInvariant()
    "$hash  $file" | Set-Content "$apk.sha256" -Encoding ascii
    Write-Host $apk
} finally {
    Pop-Location
}
