# Disposable GitHub-hosted runner only. Do not change an existing installation.
$ErrorActionPreference = 'Stop'
if ($env:SETUP_TEST_RUNNER -ne 'github-hosted') { throw 'Use a GitHub-hosted runner.' }
$folder = Join-Path $env:LOCALAPPDATA 'Programs\Windows Preview'
function Test-FirstLaunch([string]$exePath) {
    $trayProcess = Start-Process $exePath -PassThru
    try {
        Start-Sleep -Seconds 3
        $command = Get-ItemPropertyValue 'HKCU:\Software\Microsoft\Windows\CurrentVersion\Run' WindowsPreview
        if ($trayProcess.HasExited -or $command -ne ('"' + $exePath + '"')) {
            throw "Unexpected sign-in entry $command"
        }
    } finally {
        if (!$trayProcess.HasExited) { Stop-Process -Id $trayProcess.Id -Force; $trayProcess.WaitForExit() }
    }
}
$link = Join-Path ([Environment]::GetFolderPath('Programs')) 'Windows Preview.lnk'
if ((Test-Path $folder) -or (Test-Path $link)) { throw 'Existing installation' }
$exe = Get-Item out/*-Setup.exe
$install = Start-Process $exe.FullName -ArgumentList '/quiet' -Wait -PassThru
if ($install.ExitCode) { throw "Setup failed with $($install.ExitCode)" }
try {
    foreach ($file in 'WindowsPreview.exe','Preview.exe','libraw.dll') {
        if ((Get-FileHash "$folder/$file").Hash -ne (Get-FileHash "build/Release/$file").Hash) {
            throw "Unexpected installed file $file"
        }
    }
    if (!(Test-Path $link) -or !(Test-Path "$folder/LICENSE")) { throw 'Missing shortcut or license' }
    $target = (New-Object -ComObject WScript.Shell).CreateShortcut($link).TargetPath
    if ($target -ne "$folder\WindowsPreview.exe") { throw "Incorrect shortcut $target" }
    Test-FirstLaunch $target
    $zip = 'out/Windows-Preview-0.6.0-x64-Portable.zip'
    Compress-Archive -Path $folder -DestinationPath $zip
    Expand-Archive $zip -DestinationPath check
    foreach ($file in Get-ChildItem $folder -File) {
        if ((Get-FileHash $file).Hash -ne (Get-FileHash "check/Windows Preview/$($file.Name)").Hash) { throw $file.Name }
    }
} finally {
    $remove = Start-Process msiexec.exe -ArgumentList '/x {E8878506-FB26-4C5E-88E8-73233603CC68} /qn /norestart' -PassThru -Wait
    if ($remove.ExitCode -or (Test-Path "$folder/WindowsPreview.exe") -or (Test-Path $link)) {
        throw "Removal failed with $($remove.ExitCode)"
    }
}

Set-Location 'check/Windows Preview'
Test-FirstLaunch (Resolve-Path .\WindowsPreview.exe).Path
$viewer = Start-Process .\Preview.exe -ArgumentList NOTICE.txt -PassThru
Start-Sleep -Seconds 5
if ($viewer.HasExited) { throw 'Portable launch failed' }
Stop-Process -Id $viewer.Id
