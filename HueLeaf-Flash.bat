@echo off
setlocal EnableExtensions DisableDelayedExpansion
set "HUELEAF_SELF=%~f0"
powershell.exe -NoProfile -ExecutionPolicy Bypass -Command "$s=[IO.File]::ReadAllText($env:HUELEAF_SELF); $n=[regex]::Match($s,'(?m)^:HUELEAF_POWERSHELL\r?$'); if(!$n.Success){exit 2}; & ([scriptblock]::Create($s.Substring($n.Index+$n.Length)))"
set "rc=%ERRORLEVEL%"
if not defined HUELEAF_NONINTERACTIVE pause
exit /b %rc%
:HUELEAF_POWERSHELL
$ErrorActionPreference='Stop'
Add-Type -AssemblyName System.IO.Compression.FileSystem
$localRoot=Split-Path -Parent $env:HUELEAF_SELF
$session=Join-Path ([IO.Path]::GetTempPath()) ('hueleaf-'+[guid]::NewGuid().ToString('N'))
$log=''
$sessionLog=''
$buildLog=''
$bootLog=''
$stage='initialization'
function Invoke-Checked($program,[string[]]$arguments) {
    & $program @arguments | Out-Host
    if($LASTEXITCODE -ne 0){throw "$program exited with status $LASTEXITCODE"}
}
function Get-Sha256($path) {
    $stream=[IO.File]::OpenRead($path)
    $sha=[Security.Cryptography.SHA256]::Create()
    try {return [BitConverter]::ToString($sha.ComputeHash($stream)).Replace('-','').ToLowerInvariant()}
    finally {$sha.Dispose(); $stream.Dispose()}
}
function Get-BasePython {
    $candidates=@(
        $env:HUELEAF_PYTHON,
        "$env:LOCALAPPDATA\Programs\Python\Python312\python.exe",
        'C:\Espressif\tools\python\v5.5.4\venv\Scripts\python.exe'
    )
    if($env:IDF_PYTHON_ENV_PATH){$candidates+=Join-Path $env:IDF_PYTHON_ENV_PATH 'Scripts\python.exe'}
    foreach($candidate in $candidates){
        if($candidate -and (Test-Path -LiteralPath $candidate -PathType Leaf)){return $candidate}
    }
    if(Get-Command py.exe -ErrorAction SilentlyContinue){
        $candidate=& py.exe -3 -c 'import sys; print(sys.executable)' 2>$null
        if($LASTEXITCODE -eq 0 -and $candidate -and (Test-Path -LiteralPath $candidate)){return $candidate}
    }
    $python=Get-Command python.exe -ErrorAction SilentlyContinue
    if($python -and $python.Source -notlike '*\WindowsApps\*'){return $python.Source}
    $winget=Get-Command winget.exe -ErrorAction SilentlyContinue
    if(!$winget){throw 'Python and WinGet are unavailable. Install Python 3.12 for your user account.'}
    Write-Host 'Installing Python 3.12 for the current Windows account...'
    Invoke-Checked $winget.Source @('install','--id','Python.Python.3.12','--exact','--scope','user','--accept-package-agreements','--accept-source-agreements')
    $candidate="$env:LOCALAPPDATA\Programs\Python\Python312\python.exe"
    if(!(Test-Path -LiteralPath $candidate)){throw 'Python installed. Reopen this BAT to refresh Windows command discovery.'}
    return $candidate
}
function Get-FlasherPython {
    $dir=if($env:HUELEAF_ENV_DIR){$env:HUELEAF_ENV_DIR}else{Join-Path $env:LOCALAPPDATA 'HueLeafFlasher\venv-v4'}
    $python=Join-Path $dir 'Scripts\python.exe'
    if(!(Test-Path -LiteralPath $python)){
        Write-Host 'Preparing a private Python environment...'
        $base=Get-BasePython
        Invoke-Checked $base @('-m','venv',$dir)
    }
    $packages=& $python -m pip list --format=json --disable-pip-version-check | ConvertFrom-Json
    $version=($packages | Where-Object name -eq 'esptool' | Select-Object -First 1).version
    if($version -ne '4.13.0'){Invoke-Checked $python @('-m','pip','install','--disable-pip-version-check','esptool==4.13.0')}
    return $python
}
function Enable-BuildGit {
    $git=Get-Command git.exe -ErrorAction SilentlyContinue
    if($git){return $git.Source}
    $candidates=@(
        $env:HUELEAF_GIT,
        "$env:ProgramFiles\Git\cmd\git.exe",
        "${env:ProgramFiles(x86)}\Git\cmd\git.exe",
        "$env:LOCALAPPDATA\Programs\Git\cmd\git.exe"
    )
    if($env:IDF_TOOLS_PATH){
        $idfGit=Join-Path $env:IDF_TOOLS_PATH 'tools\idf-git'
        if(Test-Path -LiteralPath $idfGit){
            $candidates+=@(Get-ChildItem -LiteralPath $idfGit -Filter git.exe -File -Recurse -ErrorAction SilentlyContinue |
                          Sort-Object FullName -Descending | Select-Object -ExpandProperty FullName)
        }
    }
    $apps=Join-Path $env:ProgramFiles 'WindowsApps'
    if(Test-Path -LiteralPath $apps){
        $candidates+=@(Get-ChildItem -LiteralPath $apps -Directory -Filter 'OpenAI.CodexPrimaryRuntime_*' -ErrorAction SilentlyContinue |
            Sort-Object Name -Descending | ForEach-Object {Join-Path $_.FullName 'dependencies\native\git\cmd\git.exe'})
    }
    foreach($file in $candidates){
        if($file -and (Test-Path -LiteralPath $file -PathType Leaf)){
            & $file --version | Out-Host
            if($LASTEXITCODE -eq 0){return $file}
        }
    }
    $winget=Get-Command winget.exe -ErrorAction SilentlyContinue
    if(!$winget){throw 'Git is required for source ZIP builds. Install Git for Windows or choose the bundled prebuilt firmware ZIP.'}
    Write-Host 'Installing Git for Windows for the current account...'
    Invoke-Checked $winget.Source @('install','--id','Git.Git','--exact','--scope','user','--accept-package-agreements','--accept-source-agreements')
    foreach($file in $candidates){
        if($file -and (Test-Path -LiteralPath $file -PathType Leaf)){return $file}
    }
    throw 'Git installation finished but git.exe was not found. Reopen the BAT or set HUELEAF_GIT.'
}
function Build-Source($root) {
    if(!(Get-Command idf.py -ErrorAction SilentlyContinue)){
        $profile=if($env:HUELEAF_IDF_PROFILE){$env:HUELEAF_IDF_PROFILE}else{'C:\Espressif\tools\Microsoft.v5.5.4.PowerShell_profile.ps1'}
        if(!(Test-Path -LiteralPath $profile)){throw 'Source archives need ESP-IDF 5.5.4. Install it or select a prebuilt firmware ZIP.'}
        . $profile | Out-Host
    }
    $gitExe=Enable-BuildGit
    $env:PATH=(Split-Path -Parent $gitExe)+';'+$env:PATH
    Write-Host "Build Git: $gitExe"
    # Match the known unsafe expression, independent of release number.
    $layout=Join-Path $root 'main\dashboard\dashboard_layout.inc'
    if(Test-Path -LiteralPath $layout -PathType Leaf){
        $sourceText=[IO.File]::ReadAllText($layout)
        $old='char value[8];snprintf(value,sizeof(value),"%d%%",s_low_percent);'
        if($sourceText.Contains($old)){
            [IO.File]::WriteAllText($layout,$sourceText.Replace($old,$old.Replace('[8]','[16]')))
            Write-Host 'Applied known battery label build fix to the temporary source copy.'
        }
    }
    $output=Join-Path $session 'idf-build'
    Push-Location $root
    try {
        $previousPreference=$ErrorActionPreference
        try {
            $ErrorActionPreference='Continue'
            idf.py -B $output "-DGIT_EXECUTABLE=$gitExe" build 2>&1 |
                Tee-Object -FilePath $buildLog | Out-Host
            $buildExit=$LASTEXITCODE
        } finally {$ErrorActionPreference=$previousPreference}
        if($buildExit -ne 0){
            $first=Select-String -LiteralPath $buildLog -Pattern 'fatal error:|error:|CMake Error' | Select-Object -First 1
            if($first){throw "ESP-IDF build failed (exit $buildExit): $($first.Line.Trim())"}
            throw "ESP-IDF build failed (exit $buildExit). See $buildLog"
        }
    }
    finally {Pop-Location}
    $argsFile=Join-Path $output 'flasher_args.json'
    if(!(Test-Path -LiteralPath $argsFile)){throw 'ESP-IDF did not produce flasher_args.json'}
    $info=Get-Content -LiteralPath $argsFile -Raw | ConvertFrom-Json
    if($info.extra_esptool_args.chip -ne 'esp32c5'){throw 'Unexpected chip in ESP-IDF build output'}
    $images=@(foreach($entry in $info.flash_files.PSObject.Properties){
        $file=Join-Path $output $entry.Value
        @{address=$entry.Name;file=$entry.Value;sha256=(Get-Sha256 $file)}
    })
    return @{directory=$output;manifest=@{chip='esp32c5';flash_size=$info.flash_settings.flash_size;flash_mode=$info.flash_settings.flash_mode;flash_freq=$info.flash_settings.flash_freq;images=$images}}
}
try {
    $logDir=Join-Path $env:LOCALAPPDATA 'HueLeafFlasher\logs'
    if($env:HUELEAF_LOG_DIR){$logDir=$env:HUELEAF_LOG_DIR}
    New-Item -ItemType Directory -Force -Path $logDir | Out-Null
    $stamp=Get-Date -Format 'yyyyMMdd-HHmmss'
    $sessionLog=Join-Path $logDir "$stamp-session.txt"
    Start-Transcript -LiteralPath $sessionLog | Out-Null
    Write-Host "Session log: $sessionLog"
    $stage='serial port detection'
    $ports=[IO.Ports.SerialPort]::GetPortNames() | Sort-Object
    if(!$ports){throw 'No serial port found. Connect the board with a USB data cable.'}
    Write-Host ('Detected ports: '+($ports -join ', '))
    $port=$env:HUELEAF_PORT
    if(!$port){
        if(@($ports).Count -eq 1){$port=@($ports)[0]}
        else {$port=Read-Host 'Enter the target COM port'}
    }
    if($port -notmatch '^COM[0-9]+$' -or $ports -notcontains $port){throw 'Choose one of the detected COM ports.'}
    Write-Host "Selected port: $port"
    $stage='firmware selection'
    $selection=$env:HUELEAF_FIRMWARE
    if(!$selection){
        Add-Type -AssemblyName System.Windows.Forms
        $dialog=New-Object Windows.Forms.OpenFileDialog
        $dialog.InitialDirectory=$localRoot
        $dialog.Title='Choose a HueLeaf firmware ZIP or flash-layout.json'
        $dialog.Filter='HueLeaf ZIP or manifest (*.zip;flash-layout.json)|*.zip;flash-layout.json'
        if($dialog.ShowDialog() -ne [Windows.Forms.DialogResult]::OK){exit 0}
        $selection=$dialog.FileName
    }
    $selection=(Resolve-Path -LiteralPath $selection).Path
    New-Item -ItemType Directory -Path $session | Out-Null
    if([IO.Path]::GetExtension($selection) -eq '.zip'){
        $expanded=Join-Path $session 'firmware'
        [IO.Compression.ZipFile]::ExtractToDirectory($selection,$expanded)
        $found=@(Get-ChildItem -LiteralPath $expanded -Recurse -Filter 'flash-layout.json' -File)
        if($found.Count -gt 1){throw 'The ZIP contains multiple firmware manifests.'}
        if($found.Count -eq 1){$selection=$found[0].FullName}
        else {
            $source=@(Get-ChildItem -LiteralPath $expanded -Recurse -Filter 'CMakeLists.txt' -File |
                    Where-Object {Test-Path -LiteralPath (Join-Path $_.DirectoryName 'partitions.csv')})
            if($source.Count -ne 1){throw 'No unique HueLeaf source project or firmware manifest was found.'}
            $stage='ESP-IDF build'
        $buildLog=Join-Path $logDir "$stamp-$port-build.txt"
        $built=Build-Source $source[0].DirectoryName
        }
    }
    if($built){$manifest=$built.manifest;$directory=$built.directory}
    else {
        $manifest=Get-Content -LiteralPath $selection -Raw | ConvertFrom-Json
        $directory=Split-Path -Parent $selection
    }
    $stage='image verification'
    if($manifest.chip -ne 'esp32c5' -or $manifest.flash_size -ne '4MB' -or
       $manifest.flash_mode -ne 'dio' -or $manifest.flash_freq -ne '80m' -or @($manifest.images).Count -ne 3){
        throw 'This flasher accepts HueLeaf ESP32-C5 4 MB firmware with DIO / 80 MHz.'
    }
    $imagePaths=@{}
    foreach($image in $manifest.images){
        $offset=[string]$image.address
        if($offset -notin @('0x2000','0x8000','0x10000') -or $imagePaths.ContainsKey($offset)){throw "Invalid image offset: $offset"}
        $file=[IO.Path]::GetFullPath((Join-Path $directory $image.file))
        if(!$file.StartsWith(($directory.TrimEnd('\')+'\'),[StringComparison]::OrdinalIgnoreCase)){throw 'Image path escapes the firmware folder.'}
        if((Get-Sha256 $file) -ne $image.sha256){throw "SHA-256 mismatch: $file"}
        $imagePaths[$offset]=$file
    }
    if((Get-Item -LiteralPath $imagePaths['0x10000']).Length -gt 0x2f0000){throw 'Application exceeds its flash partition.'}
    if((Get-Sha256 $imagePaths['0x8000']) -ne '47b4a1809909f1c636f07a6c57f8c6094a4f1ff8e0280d0428021358b8156c23'){throw 'Unexpected partition layout. No data written.'}
    if($env:HUELEAF_BUILD_ONLY -eq '1'){Write-Host 'Image verification passed; build-only mode. No device write.';exit 0}
    $stage='Python environment'
    $python=Get-FlasherPython
    $log=Join-Path $logDir "$stamp-$port-flash.txt"
    $arguments=@('-m','esptool','--chip','esp32c5','--port',$port,'--baud','460800',
                 '--after','watchdog_reset','write_flash','--flash_mode','dio','--flash_size','4MB','--flash_freq','80m')
    foreach($offset in '0x2000','0x8000','0x10000'){$arguments+=@($offset,$imagePaths[$offset])}
    $stage='flash write and verification'
    Write-Host "Flashing verified images via $port..."
    & $python @arguments 2>&1 | Tee-Object -FilePath $log
    if($LASTEXITCODE){throw 'Flashing failed. Check the log and release BOOT before restarting.'}
    if(@(Select-String -LiteralPath $log -SimpleMatch 'Hash of data verified.').Count -lt 3){throw 'esptool did not report all three verifications.'}
    Write-Host 'All three images verified. Watchdog reset requested.'
    $stage='startup and screen refresh'
    Write-Host 'Waiting for startup and screen refresh (up to 65 seconds)...'
    $bootLog=Join-Path $logDir "$stamp-$port-boot.txt"
    $limit=(Get-Date).AddSeconds(65)
    $buffer=''
    $serial=New-Object IO.Ports.SerialPort($port,115200)
    $serial.DtrEnable=$false
    $serial.RtsEnable=$false
    try {
        while((Get-Date) -lt $limit){
            if(!$serial.IsOpen){
                try {$serial.Open()}catch{Start-Sleep -Milliseconds 400;continue}
            }
            $buffer+=$serial.ReadExisting()
            if($buffer -match 'DRF busy|streamed frame flushed' -and $buffer -match 'STA up|provision AP|Wi-Fi management ready'){break}
            Start-Sleep -Milliseconds 300
        }
    } catch {Write-Warning "Serial startup check unavailable: $($_.Exception.Message)"}
    finally { $serial.Dispose(); [IO.File]::WriteAllText($bootLog,$buffer) }
    $buffer -split "\r?\n" | Select-String 'App version|DRF busy|streamed frame flushed|STA up|provision AP|waiting for download' | ForEach-Object {Write-Host $_.Line}
    if($buffer -notmatch 'DRF busy|streamed frame flushed'){throw 'Flash verified, but no screen refresh was observed in the startup log.'}
    if($buffer -notmatch 'STA up|provision AP|Wi-Fi management ready'){throw 'Flash verified, but Wi-Fi startup was not observed in the startup log.'}
    Write-Host "Logs: $logDir"
    exit 0
} catch {
    $failure=$_
    $message=$failure.Exception.Message
    $errorLog=if($sessionLog){[IO.Path]::ChangeExtension($sessionLog,'.error.txt')}else{Join-Path ([IO.Path]::GetTempPath()) "hueleaf-error-$PID.txt"}
    try {
        @("Time: $(Get-Date -Format o)","Stage: $stage","Error: $message",
          "Session: $sessionLog","Build: $buildLog","Flash: $log","Boot: $bootLog",
          $failure.ScriptStackTrace) | Set-Content -LiteralPath $errorLog -Encoding UTF8
        Write-Host "Error report: $errorLog"
    } catch {Write-Host "Could not save error report: $($_.Exception.Message)"}
    Write-Host $message -ForegroundColor Red
    if($log){Write-Host "Log: $log"}
    exit 1
}
finally {
    if($sessionLog){try {Stop-Transcript | Out-Null}catch{}}
}
