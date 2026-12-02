# Windows PowerShell 5.1. Build, verify, flash, then reset. Never erase NVS/cache.
param([ValidatePattern('^COM[0-9]+$')][string]$Port='COM4', [switch]$SkipBuild)
$ErrorActionPreference='Stop'
$root=$PSScriptRoot
$py='C:\Espressif\python_env\idf5.5_py3.14_env\Scripts\python.exe'
$rc=1
$transcript=$false
try {
    Start-Transcript -Path (Join-Path $root ('flash-' + (Get-Date -Format 'yyyyMMdd-HHmmss') + '.log')) | Out-Null
    $transcript=$true
    if (!(Test-Path -LiteralPath $py)) { throw "Python not found: $py" }
    if (!$SkipBuild) {
        & powershell.exe -NoProfile -ExecutionPolicy Bypass -File (Join-Path $root 'Build-Firmware.ps1')
        if ($LASTEXITCODE -ne 0) { throw 'Build failed. Nothing flashed.' }
    }
    $fw=Join-Path $root 'firmware'
    if (Test-Path (Join-Path $fw 'BUILD_REQUIRED.txt')) { throw 'Build required; no current images.' }
    $layout=Get-Content -LiteralPath (Join-Path $fw 'flash-layout.json') -Raw | ConvertFrom-Json
    if ($layout.version -ne 'v2026.12.02.3' -or $layout.chip -ne 'esp32c5' -or $layout.flash_size -ne '4MB' -or $layout.flash_mode -ne 'dio' -or $layout.flash_freq -ne '80m' -or $layout.images.Count -ne 3) { throw 'Unexpected firmware layout or version.' }
    $expected=@{'0x2000'='bootloader-0x2000.bin'; '0x8000'='partition-table-0x8000.bin'; '0x10000'='hueleaf-app-0x10000.bin'}
    $limits=@{'0x2000'=0x6000; '0x8000'=0x1000; '0x10000'=0x2f0000}
    foreach ($addr in $expected.Keys) {
        $item=@($layout.images | Where-Object {$_.address -eq $addr})
        if ($item.Count -ne 1 -or $item[0].file -ne $expected[$addr]) { throw "Invalid image mapping: $addr" }
        $path=Join-Path $fw $expected[$addr]
        $size=(Get-Item -LiteralPath $path).Length
        if ($size -le 0 -or $size -gt $limits[$addr] -or $size -ne $item[0].size) { throw "Invalid size: $path" }
        if ((Get-FileHash -LiteralPath $path -Algorithm SHA256).Hash -ne $item[0].sha256) { throw "SHA256 mismatch: $path" }
    }
    # Also check the embedded ESP-IDF application version, not just the manifest.
    $app=[IO.File]::ReadAllBytes((Join-Path $fw $expected['0x10000']))
    if ([BitConverter]::ToUInt32($app,32) -ne 2882360370 -or [Text.Encoding]::ASCII.GetString($app,48,32).Trim([char]0) -ne 'v2026.12.02.3') { throw 'Application descriptor/version mismatch.' }
    Write-Host 'Images verified. Close all serial monitors. No erase-flash will be performed.'
    & $py -m serial.tools.list_ports -v
    $base=@('-m','esptool','--chip','esp32c5','-p',$Port,'-b','115200')
    # First try existing ROM mode, then native USB reset if communication permits.
    & $py @base --before no_reset --after no_reset --no-stub flash_id
    $connected=($LASTEXITCODE -eq 0)
    if (!$connected) {
        & $py @base --before usb_reset --after no_reset --no-stub flash_id
        $connected=($LASTEXITCODE -eq 0)
    }
    if (!$connected) {
        & $py @base --before default_reset --after no_reset --no-stub flash_id
        $connected=($LASTEXITCODE -eq 0)
    }
    while (!$connected) {
        Write-Host 'No ROM connection. Unplug USB, power off completely (battery may keep it alive).'
        Write-Host 'Hold BOOT, reconnect USB / power on, release BOOT after enumeration.'
        $answer=Read-Host 'Press ENTER to retry; Q to quit (no flash has occurred)'
        if ($answer -eq 'Q') { throw 'Cancelled before flashing.' }
        & $py -m serial.tools.list_ports -v
        & $py @base --before no_reset --after no_reset --no-stub flash_id
        $connected=($LASTEXITCODE -eq 0)
    }
    Push-Location $fw
    try {
        & $py @base --before no_reset --after no_reset --no-stub write_flash --flash_mode dio --flash_freq 80m --flash_size 4MB 0x2000 bootloader-0x2000.bin 0x8000 partition-table-0x8000.bin 0x10000 hueleaf-app-0x10000.bin
        if ($LASTEXITCODE -ne 0) { throw 'Flash failed; check log and retry. Do not erase flash.' }
    } finally { Pop-Location }
    $rc=0
    Write-Host 'Flash verified. Release BOOT. Attempting watchdog reset.'
    & $py @base --before no_reset --after watchdog_reset --no-stub flash_id
    if ($LASTEXITCODE -ne 0) { Write-Warning 'Flash succeeded but automatic reset did not. Power off/on without holding BOOT.' }
    else { Write-Host 'Reset command completed. Confirm v2026.12.02.3 in monitor.' }
} catch { Write-Host $_.Exception.Message -ForegroundColor Red }
finally { if ($transcript) { Stop-Transcript | Out-Null } }
exit $rc
