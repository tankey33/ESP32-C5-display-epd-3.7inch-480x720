# Windows PowerShell 5.1; no flash or erase is performed.
param([string]$IdfPath = 'D:\Document\Codex\2026-11-20\w\work\esp\v5.5.4\esp-idf', [string]$ToolsPath = 'C:\Espressif')
$ErrorActionPreference = 'Stop'
$root = $PSScriptRoot
$env:IDF_TOOLS_PATH = $ToolsPath
$log = Join-Path $root ('build-' + (Get-Date -Format 'yyyyMMdd-HHmmss') + '.log')
# Prevent flashing any older artifact after an unsuccessful build.
Set-Content -LiteralPath (Join-Path $root 'firmware\BUILD_REQUIRED.txt') -Value 'Build not verified; do not flash.'
. (Join-Path $IdfPath 'export.ps1')
$py = (Get-Command python.exe -CommandType Application | Select-Object -First 1).Source
$idf = Join-Path $IdfPath 'tools\idf.py'
function Invoke-CheckedBuild([string]$Action) {
    $previous = $ErrorActionPreference
    try {
        # PowerShell 5.1 treats native stderr as ErrorRecord; rely on the real exit code.
        $ErrorActionPreference = 'Continue'
        & $py $idf $Action 2>&1 | Tee-Object -FilePath $log -Append
        $code = $LASTEXITCODE
    } finally { $ErrorActionPreference = $previous }
    if ($code -ne 0) {
        $first = Select-String -Path $log -Pattern 'fatal error:|\berror:|undefined reference|region .* overflowed|CMake Error' | Select-Object -First 1
        if ($first) { Write-Host "First compiler error: $($first.Line)" -ForegroundColor Red }
        throw "ESP-IDF $Action failed (exit $code). See $log. Nothing flashed."
    }
}
Push-Location (Join-Path $root 'source')
try {
    if (!(Select-String -Path sdkconfig -Pattern '^CONFIG_IDF_TARGET="esp32c5"$' -Quiet)) { throw 'Wrong target. Expected esp32c5.' }
    Invoke-CheckedBuild 'reconfigure'
    Invoke-CheckedBuild 'build'
    & $py (Join-Path $root 'tests\package_firmware.py')
    if ($LASTEXITCODE -ne 0) { throw 'Package validation failed' }
} finally { Pop-Location }
Write-Host 'Build and packaging complete. Verify firmware/flash-layout.json before flashing.'
