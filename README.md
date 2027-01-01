# Windows Preview · File Explorer previews

## Download for Windows 11 x64

**[Portable ZIP](https://github.com/Med-Yassin-Ghaoui/WindowsFinder/releases/download/v0.5.0/Windows-Preview-0.5.0-x64-Portable.zip)** · **[Setup EXE](https://github.com/Med-Yassin-Ghaoui/WindowsFinder/releases/download/v0.5.0/Windows-Preview-0.5.0-x64-Setup.exe)** · [PowerShell](#install-with-powershell)

**Portable** — Choose **Extract All**, open the extracted folder and double-click **WindowsPreview.exe**. Keep the whole folder together. Quit any running copy first. Settings are shared with the installed version. Choose the Portable ZIP above instead of GitHub's automatic source code archive.

Double-click **Windows-Preview-0.5.0-x64-Setup.exe**, choose **OK** to install, then **Yes** to launch. Select a local file in Explorer and press **Space**. No terminal or separate runtime download is needed.

This beta is unsigned. Windows may show an unknown publisher warning. Check the [release page](https://github.com/Med-Yassin-Ghaoui/WindowsFinder/releases/tag/v0.5.0) for the checksum and download details.

## Install with PowerShell

Paste this block into a regular PowerShell window for a fresh installation. It verifies the 0.5.0 installer checksum, installs for your account and starts Windows Preview. If you already installed a 0.5.0 test build, quit and uninstall it first.

```powershell
& {
    $ErrorActionPreference = 'Stop'
    $url = 'https://github.com/Med-Yassin-Ghaoui/WindowsFinder/releases/download/v0.5.0/Windows-Preview-0.5.0-x64-Setup.exe'
    $setup = Join-Path $env:TEMP "WindowsPreview-$([guid]::NewGuid()).exe"
    try {
        Invoke-WebRequest -UseBasicParsing -Uri $url -OutFile $setup
        if ((Get-FileHash $setup -Algorithm SHA256).Hash -ne '440A2CF0D3AC558D8162C83B1582198FF3484815EC896B959448208259940B4E') {
            throw 'Installer checksum mismatch'
        }
        $result = Start-Process $setup -ArgumentList '/quiet' -Wait -PassThru
        if ($result.ExitCode -eq 3010) { Write-Output 'Restart Windows to finish installation.'; return }
        if ($result.ExitCode) { throw "Setup exited with code $($result.ExitCode)" }
        Start-Process "$env:LOCALAPPDATA\Programs\Windows Preview\WindowsPreview.exe"
    } finally {
        Remove-Item -LiteralPath $setup -ErrorAction SilentlyContinue
    }
}
```

## How it works

Windows Preview is an open-source preview utility for Windows 11 x64. Select a local file in File Explorer and press **Space**. Explorer keeps keyboard focus so you can browse with the arrow keys. Press Space again to close the preview.


The tray app uses a low-level keyboard hook for the Explorer shortcut. You can pause it or quit from the tray. Switching apps releases the preview's temporary topmost position. Videos start muted. Move the pointer for the seek bar, press K to pause or resume, and M to toggle sound.

## Install or run from the build folder

- The installer uses `%LOCALAPPDATA%/Programs/Windows Preview`. Reopen Windows Preview from Start at any time. No file associations are changed.
- For local development, run `build/Release/WindowsPreview.exe`. Only one tray copy runs at a time. Quit it before switching copies or rebuilding.
- Click the blue eye in the notification area, possibly under the overflow arrow. Choose Space or Ctrl+Space, pause or resume shortcuts, or open Settings. Launch at sign-in is optional and off by default. Windows Startup settings can independently block it. Quit closes the viewer and tray.
- By default the viewer process stays available for 15 seconds after close. Media, files and the previous window are released. Uncheck this option in Settings to exit after each close.
- To uninstall, quit from the tray and remove Windows Preview under Windows Settings > Apps > Installed apps. For a portable copy, first turn off launch at sign-in, then quit and remove only the files you copied.

The shortcut is for File Explorer file lists on fixed or removable drives. Cloud placeholders, reparse points, desktop icons, dialogs and other file managers are outside this build. If another utility has the same shortcut, try the alternate one in Settings.

For the standalone picker open `build/Release/Preview.exe` or drop a file onto it. Keep both executables and libraw.dll together. Standalone files have no Explorer navigation context.

| File | Preview |
| --- | --- |
| Photos | JPEG, PNG, BMP, first frame of GIF, first page of TIFF, plus WebP and HEIC/HEIF when their Windows codecs are available. Up to 32 MP and 256 MiB input. |
| Sony ARW | Camera-embedded JPEG only. No sensor development. Other RAW types get file details. |
| Video | Starts muted. Move the pointer to show playback controls and a seek bar. MP4, MOV and other containers depend on Windows codecs. Preview frames are limited to 1920 pixels on the long edge. |
| Audio | Plays immediately with symbol controls. MP3 and WAV supported, other formats depend on codecs. |
| PDF | First page, then one page at a time. Rendered resolution up to 3200 pixels on the long edge. Password entry is unsupported. |
| Text, code and HTML | Up to 256 KiB, with a visible truncation notice. UTF-8, UTF-16 and Windows-1252 fallback. HTML shows literal source. No scripts, remote resources or active page rendering. |
| Other local items | A file or folder card with name and available metadata. No automatic launch or shortcut following. |

| Control | Action |
| --- | --- |
| Space in Explorer | Open the selected item |
| Left / Right | Browse in Explorer's view order, stopping at the ends. With several selected, visit only selected items |
| Ctrl+O | Choose another file |
| K / M | Play or pause / mute or unmute media |
| Wheel or Page Up / Page Down | Turn PDF pages or scroll text |
| Ctrl+wheel | Zoom a PDF page or adjust text size |
| Home / End | Jump to the beginning or end of text |
| Move the mouse | Show the top bar for 1.6 seconds after the last movement |
| Top right | Minimize, toggle full screen, or close |
| F11 | Toggle full screen and refit the image |
| 0 or F | Fit the whole image |
| 1 | One embedded JPEG pixel per physical screen pixel |
| Double-click | Switch between fit and actual pixels |
| Wheel on photos | Zoom out onto black or zoom in around the pointer, up to 16× native size |
| Drag | Move the window when the photo fits, or pan when larger |
| Shift+drag | Move the window even when zoomed |
| Click Rotate at the top left, or press R | Turn clockwise and center the photo in the same window |
| Shift+R | Turn counterclockwise |
| I | Toggle file information, including source diagnostics for Sony ARWs |
| Esc | Leave full screen or close the window |
| Space | Close the focused viewer |

Each photo opens in a borderless window matching its original aspect ratio within 90% of the work area. Rotation keeps the window fixed and fits the whole photo against black. Repeated clicks work without moving the pointer. Zoom out to 10% of the smaller of fit and native size. Full screen stays on when browsing. Rotation and zoom reset with each new file. Diagnostics report the original upright JPEG dimensions. Zooming beyond 100% enlarges those pixels. No RAW development, enhancement, export or companion file lookup takes place.

## Build on Windows 11 x64

Use Visual Studio 2022 Build Tools with Desktop development with C++, a Windows SDK, and CMake 3.24+. Configure downloads the [LibRaw 0.22.3 Win64 package](https://www.libraw.org/download) into the build tree and verifies its pinned SHA-256. For offline configuration put the matching archive at `build/LibRaw-0.22.3-Win64.zip`. Review the license files in the extracted package before redistribution.

```powershell
cmake -S . -B build -G "Visual Studio 17 2022" -A x64
cmake --build build --config Release --parallel
ctest --test-dir build -C Release --output-on-failure
.\build\Release\WindowsPreview.exe
```

## License and contributions

Windows Preview code and documentation are available under the [MIT License](LICENSE). LibRaw and Microsoft runtime files have separate terms described in [the distribution notice](packaging/NOTICE.txt).

For bug reports, include your Windows build, steps to reproduce and expected behavior. Remove private filenames and use synthetic samples where possible. For code changes, run CTest and describe any interactive checks in your pull request.

## Check a shoot

For manual Explorer testing, open two tabs with different ARWs selected. Check Space in both tabs, hold Space, and close using Space and Esc. Try typing a space during rename, in search and in the address bar. Cancel without saving. Select two nonadjacent ARWs and browse in both directions, including full screen. Check that the selection stays unchanged. Test the tray's Pause and Resume commands.

The optional interactive test `ExplorerCheck.exe "C:\Photos\Test\shot.ARW" --navigate` requires the tray app to be running and that exact ARW already focused in Explorer when the test runs. Use a delayed launch to allow time to focus Explorer. It sends test shortcuts, opens actual photos and returns focus to Explorer. Omit `--navigate` for a toggle-only test. RenderCheck briefly shows its test window during the minimize/restore check.

For local ILCE-7M3 samples, set the path below. The comparison requires Python 3.9+ and uses only its standard library. It checks the chosen bytes against TIFF IFD0 tags 513 and 514, orientation and whole-file hashes. It also corrupts JPEG headers in temporary copies of the first sample to test fallback and failure. The test expects a 160 × 120 thumbnail. Use trusted test files.

```powershell
$shots = (Get-ChildItem 'C:\Photos\Test' -Filter *.ARW -File).FullName
.\build\Release\Inspect.exe @shots
python tests/compare.py build/Release/Inspect.exe @shots
.\build\Release\RenderCheck.exe $shots[0]
.\build\Release\Preview.exe $shots[0]
```

## Test and package

For the optional viewer tests, use an interactive Windows session with Python and Pillow installed. The commands below generate synthetic files using a test-only copy of FFmpeg. Check the output for skipped formats.

~~~powershell
python -m pip install --target build/test-tools imageio-ffmpeg==0.6.0
python tests/fixtures.py
.\build\Release\RenderCheck.exe 'build/fixtures/01 landscape.jpg' --formats
~~~

Use x64 CPython 3.9 through 3.12 with the built-in msilib module for packaging. Build Release first. Use a Visual Studio 2022 x64 redistributable directory, discovered automatically or supplied with --crt.

~~~powershell
cmake --build build --config Release --target Setup
~~~

The Setup target embeds the MSI in a standalone EXE in `out`. Distribute only the EXE. Quit and remove an older 0.5.0 test package before installing another build of the same version. See [PERFORMANCE.md](PERFORMANCE.md) for measurements and the regression checklist.

## Visual check

1. Try landscape and portrait, monochrome and vivid, compressed and uncompressed files. Check orientation and the look against camera playback.
2. Press I and note the chosen JPEG dimensions and hash. Toggle fit and 100%, pan and rotate. Confirm the same source throughout and check that four turns restore the original orientation.
3. For an independent visual reference, use an existing ExifTool installation to extract PreviewImage into a new temporary directory. Open that JPEG at 100% on the same monitor in a viewer that honors the same color space. These embedded JPEGs may rely on Adobe RGB metadata in the ARW that a standalone JPEG viewer cannot see. A separately shot camera JPEG can also differ.
4. Use Ctrl+O to try a second shot. Check that it starts fitted. Close with Esc.

```powershell
$dest = New-Item -ItemType Directory -Path (Join-Path $env:TEMP ([guid]::NewGuid().ToString()))
exiftool -b -PreviewImage -w (Join-Path $dest.FullName '%f.jpg') $shots[0]
Get-ChildItem $dest.FullName -Filter *.jpg | Get-FileHash
```
