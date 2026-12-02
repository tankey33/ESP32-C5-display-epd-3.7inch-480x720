# Windows PowerShell 5.1; no flash or erase is performed.
param([string]$IdfPath = 'D:\Document\Codex\2026-11-20\w\work\esp\v5.5.4\esp-idf', [string]$ToolsPath = 'C:\Espressif')
$ErrorActionPreference = 'Stop'
$root = $PSScriptRoot
$env:IDF_TOOLS_PATH = $ToolsPath
. (Join-Path $IdfPath 'export.ps1')
Push-Location (Join-Path $root 'source')
try {
    if (!(Select-String -Path sdkconfig -Pattern '^CONFIG_IDF_TARGET="esp32c5"$' -Quiet)) { throw 'Wrong target. Expected esp32c5.' }
    idf.py reconfigure
    if ($LASTEXITCODE -ne 0) { throw 'Reconfigure failed' }
    idf.py build
    if ($LASTEXITCODE -ne 0) { throw 'Build failed' }
    python (Join-Path $root 'tests\package_firmware.py')
    if ($LASTEXITCODE -ne 0) { throw 'Package validation failed' }
} finally { Pop-Location }
Write-Host 'Build and packaging complete. Verify firmware/flash-layout.json before flashing.'
