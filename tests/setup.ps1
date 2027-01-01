# Disposable GitHub-hosted runner only. Do not change an existing installation.
$ErrorActionPreference = 'Stop'
if ($env:SETUP_TEST_RUNNER -ne 'github-hosted') { throw 'Use a GitHub-hosted runner.' }
$folder = Join-Path $env:LOCALAPPDATA 'Programs\Windows Preview'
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
} finally {
    $remove = Start-Process msiexec.exe -ArgumentList '/x {C344AF9F-1160-4261-9828-13E4E8A599F2} /qn /norestart' -PassThru -Wait
    if ($remove.ExitCode -or (Test-Path "$folder/WindowsPreview.exe") -or (Test-Path $link)) {
        throw "Removal failed with $($remove.ExitCode)"
    }
}
