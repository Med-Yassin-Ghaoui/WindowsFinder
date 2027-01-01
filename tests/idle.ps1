param([int]$Seconds = 300)
$ErrorActionPreference = 'Stop'
Add-Type -TypeDefinition @'
using System;
using System.Runtime.InteropServices;
public static class PreviewMemory {
    [DllImport("kernel32.dll", SetLastError=true)]
    static extern bool K32GetProcessMemoryInfo(IntPtr h, [Out] byte[] counters, uint bytes);
    public static long PrivateBytesResident(IntPtr process) {
        // PROCESS_MEMORY_COUNTERS_EX2 on 64-bit Windows.
        byte[] buffer=new byte[96];
        if (IntPtr.Size!=8 || !K32GetProcessMemoryInfo(process,buffer,96))
            throw new System.ComponentModel.Win32Exception();
        return BitConverter.ToInt64(buffer,80);
    }
}
'@
$tray = Get-Process WindowsPreview
if (@($tray).Count -ne 1) { throw 'Expected a single Windows Preview resident.' }
$before = $tray.CPU
$clock = [Diagnostics.Stopwatch]::StartNew()
$samples = do {
    if (Get-Process Preview -ErrorAction SilentlyContinue) { throw 'Viewer active during idle test.' }
    $tray.Refresh()
    [PreviewMemory]::PrivateBytesResident($tray.Handle) / 1MB
    if ($clock.Elapsed.TotalSeconds -ge $Seconds) { break }
    Start-Sleep -Seconds ([Math]::Min(5,$Seconds))
} while ($true)
$memory = $samples | Measure-Object -Maximum -Average
[pscustomobject]@{
    ElapsedSeconds = $clock.Elapsed.TotalSeconds
    CpuPercentOfOneCore = 100 * ($tray.CPU - $before) / $clock.Elapsed.TotalSeconds
    MeanPrivateWorkingSetMiB = $memory.Average
    PeakSampledPrivateWorkingSetMiB = $memory.Maximum
    HandleCount = $tray.HandleCount
}
