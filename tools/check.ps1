param([Parameter(Mandatory)][string]$Port)
$ErrorActionPreference = 'Stop'
$serial = [System.IO.Ports.SerialPort]::new($Port, 115200)
$serial.DtrEnable = $true
$serial.ReadTimeout = 400
$serial.WriteTimeout = 1000

function Read-DetectorStatus([string]$Expected, [int]$TimeoutMs = 12000, [int]$Page = -1) {
    $timer = [Diagnostics.Stopwatch]::StartNew()
    $last = ''
    while ($timer.ElapsedMilliseconds -lt $TimeoutMs) {
        try { $last = $serial.ReadLine().Trim() }
        # USB CDC can buffer the last notification until the next host write.
        catch [TimeoutException] { $serial.Write('?'); continue }
        if ($last -match '^BLE state=error') { throw $last }
        if ($last -match "^BLE state=$Expected count=(\d+)\+? page=(\d+)/(\d+) oled=(\w+)") {
            if ($Page -ge 0 -and [int]$Matches[2] -ne $Page) { continue }
            if ($Matches[4] -ne 'OK') { throw 'OLED did not acknowledge I2C.' }
            Write-Host $last
            return @{ Count = [int]$Matches[1]; Page = [int]$Matches[2]; Pages = [int]$Matches[3] }
        }
    }
    throw "Timed out waiting for $Expected. Last line: $last"
}

function Test-DetectorScreen([int]$Rows) {
    $serial.Write('v??')
    $pixels = @()
    while ($pixels.Count -lt 40) {
        $line = $serial.ReadLine().Trim()
        if ($line -match '^BLE state=') { continue }
        if ($line -notmatch '^[.#]{72}$') { throw 'Unexpected screen data.' }
        $pixels += $line
    }
    if ($Rows -eq 0) {
        if ($pixels[7].Contains('#') -or ($pixels[10..28] -join '') -notmatch '#') {
            throw 'Expected the device count screen.'
        }
    } else {
        if ($pixels[7] -ne ('#' * 72)) { throw 'Missing list header.' }
        for ($row = 0; $row -lt $Rows; ++$row) {
            $y = 16 + 16 * $row
            $lines = $pixels[$y..($y + 5)]
            $address = ($lines | ForEach-Object { $_.Substring(0, 48) }) -join ''
            $signal = ($lines | ForEach-Object { $_.Substring(52) }) -join ''
            if (!$address.Contains('#') -or !$signal.Contains('#')) { throw 'Empty address or signal.' }
        }
    }
}

try {
    $serial.Open()
    Start-Sleep -Milliseconds 750
    $serial.DiscardInBuffer()
    $serial.Write('r')
    $null = Read-DetectorStatus 'scanning' 3000
    $initial = Read-DetectorStatus 'ready'
    if ($initial.Page -ne 0 -or $initial.Pages -ne [Math]::Ceiling($initial.Count / 2)) {
        throw 'Unexpected initial page or page count.'
    }
    $serial.Write('l?')
    $addresses = @{}
    $previous = 128
    while ($true) {
        $line = $serial.ReadLine().Trim()
        if ($line -eq 'END') { break }
        if ($line -match '^BLE state=') { continue }
        if ($line -notmatch '^([0-9A-F]{12}) (-?\d+) dBm$') { throw 'Invalid address or RSSI.' }
        $address = $Matches[1]
        $signal = [int]$Matches[2]
        if ($addresses.ContainsKey($address)) { throw 'Duplicate address.' }
        if ($signal -lt -127 -or $signal -gt 20 -or $signal -gt $previous) {
            throw 'RSSI out of range or out of order.'
        }
        $addresses[$address] = $signal
        $previous = $signal
    }
    if ($addresses.Count -ne $initial.Count) { throw 'List length differs from the count.' }
    if ($addresses.Count) {
        $range = $addresses.Values | Measure-Object -Minimum -Maximum
        Write-Host "Unique addresses: $($addresses.Count), RSSI: $($range.Minimum) to $($range.Maximum) dBm"
    }
    Test-DetectorScreen 0
    for ($i = 1; $i -le $initial.Pages + 1; $i++) {
        $serial.Write('n')
        $expectedPage = $i % ($initial.Pages + 1)
        $current = Read-DetectorStatus 'ready' 3000 $expectedPage
        if ($current.Count -ne $initial.Count) {
            throw 'Page sequence or count changed.'
        }
        if ($expectedPage) {
            Test-DetectorScreen ([Math]::Min(2, $initial.Count - 2 * ($expectedPage - 1)))
        } else {
            Test-DetectorScreen 0
        }
    }
    Write-Host 'PASS: rescan, OLED buffers, address/RSSI list, paging and wraparound.'
} finally {
    $serial.Dispose()
}
