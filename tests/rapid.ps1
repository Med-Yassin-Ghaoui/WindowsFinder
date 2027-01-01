# Interactive test. Only sends Space in the disposable Explorer folder and its preview.
param([int]$Rounds=2, [switch]$Control)
$ErrorActionPreference='Stop'
Add-Type -TypeDefinition @'
using System;
using System.Text;
using System.Runtime.InteropServices;
public static class RapidCheck {
    [DllImport("user32.dll")] public static extern IntPtr GetForegroundWindow();
    [DllImport("user32.dll")] static extern void keybd_event(byte vk,byte scan,uint flags,UIntPtr extra);
    [DllImport("user32.dll")] static extern short GetAsyncKeyState(int key);
    [DllImport("user32.dll",CharSet=CharSet.Unicode)] static extern int GetClassName(IntPtr h,StringBuilder buf,int n);
    [DllImport("user32.dll",CharSet=CharSet.Unicode)] static extern int GetWindowText(IntPtr h,StringBuilder buf,int n);
    [DllImport("user32.dll")] public static extern bool IsWindow(IntPtr h);
    public static bool IsPreview(IntPtr h,string name) {
        var b=new StringBuilder(500);
        GetClassName(h,b,500);
        if (b.ToString()!="WindowsPreviewSurface") return false;
        GetWindowText(h,b,500);
        return b.ToString().StartsWith(name+"  ",StringComparison.Ordinal);
    }
    public static void Space(IntPtr expected,bool ctrl) {
        if(expected==IntPtr.Zero || GetForegroundWindow()!=expected) throw new Exception("Focus changed");
        foreach(int vk in new[]{16,17,18,32,91,92})
            if (GetAsyncKeyState(vk)<0) throw new Exception("Keyboard in use");
        if(ctrl) keybd_event(17,0,0,UIntPtr.Zero);
        keybd_event(32,0,0,UIntPtr.Zero);
        keybd_event(32,0,2,UIntPtr.Zero);
        if(ctrl) keybd_event(17,0,2,UIntPtr.Zero);
    }
}
'@
$names='01 landscape.jpg','04 pages.pdf','05 hello.txt','06 source.html','15 synthetic.mp4'
$source=(Resolve-Path 'build\fixtures').Path
$folder=(New-Item -ItemType Directory -Path (Join-Path 'build' ('rapid-'+[Guid]::NewGuid()))).FullName
foreach ($name in $names) { Copy-Item -LiteralPath (Join-Path $source $name) -Destination $folder }
$shell=New-Object -ComObject Shell.Application
Start-Process explorer.exe -ArgumentList ('/select,"'+(Join-Path $folder $names[-1])+'"')
Start-Sleep -Milliseconds 1500
$window=$shell.Windows() | Where-Object { $_.Document.Folder.Self.Path -eq $folder } | Select-Object -First 1
if (!$window) { throw 'Missing test folder' }
$origin=[IntPtr]$window.HWND
$doc=$window.Document
for ($i=0;$i -lt $Rounds;$i++) {
    foreach ($name in $names) {
        if ([RapidCheck]::GetForegroundWindow() -ne $origin -or $doc.Folder.Self.Path -ne $folder) { throw 'Focus changed' }
        $item=$doc.Folder.ParseName($name)
        # Empty selection first, so the shortcut cannot rely on a previous file.
        $doc.SelectItem($item,4)
        Start-Sleep -Milliseconds 350
        if ([RapidCheck]::GetForegroundWindow() -ne $origin -or $doc.Folder.Self.Path -ne $folder) { throw 'Focus changed' }
        $doc.SelectItem($item,29)
        [RapidCheck]::Space($origin,$Control.IsPresent)
        $clock=[Diagnostics.Stopwatch]::StartNew()
        do {
            $viewer=[RapidCheck]::GetForegroundWindow()
            if ($viewer -ne $origin) { break }
            Start-Sleep -Milliseconds 10
        } while ($clock.ElapsedMilliseconds -lt 5000)
        if (![RapidCheck]::IsPreview($viewer,$name)) { throw "Missed or wrong preview for $name" }
        "$name opened after immediate Space in $($clock.ElapsedMilliseconds) ms"
        [RapidCheck]::Space($viewer,$false)
        for ($attempt=0;$attempt -lt 100 -and [RapidCheck]::IsWindow($viewer);$attempt++) { Start-Sleep -Milliseconds 15 }
        if ([RapidCheck]::IsWindow($viewer) -or [RapidCheck]::GetForegroundWindow() -ne $origin) { throw "Close failed for $name" }
        if ($doc.SelectedItems().Item(0).Name -ne $item.Name) { throw 'Selection changed' }
    }
}
if ($doc.Folder.Self.Path -eq $folder -and [RapidCheck]::GetForegroundWindow() -eq $origin) {
    $window.Quit()
}
"Passed $($Rounds*$names.Count) immediate selections"
