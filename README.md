# Windows Preview

**Select a file in File Explorer and press Space to see what's inside.** Use the arrow keys to browse the rest of the folder. Press Space again to close the preview, right where you left off.

## Just want a quick look?

Sometimes you double-click a photo and Windows asks which app to use. If you’re just trying to find the right shot, select the file and press **Space** instead. Your default apps stay the same.

| When Windows asks you to choose an app | When you press Space in Windows Preview |
| :---: | :---: |
| <img src="docs/screenshots/choose-app.png" width="210" alt="Windows asking which app to use to open a JPG photo"> | <img src="docs/screenshots/photo-preview.png" width="440" alt="Windows Preview showing the photo of a red car on a mountain road"> |

**How much time could you save?** If moving to the next preview saves you 2 seconds per file compared with opening and closing a separate app, that’s **1 minute for 30 files** or **5 minutes for 150 files**. This example assumes you’d open each file individually. If you already browse with the arrow keys in a photo viewer, you may save less.

## Get Windows Preview

Free and open source for Windows 11 (64-bit Intel or AMD PCs).

| Choose a download | What to do |
| --- | --- |
| **[Download the installer](https://github.com/Med-Yassin-Ghaoui/WindowsFinder/releases/download/v0.6.0/Windows-Preview-0.6.0-x64-Setup.exe)** · 4.5 MB | Double-click the download. Choose **OK**, then **Yes** to start. You can open it again from the Start menu. |
| **[Download the portable ZIP](https://github.com/Med-Yassin-Ghaoui/WindowsFinder/releases/download/v0.6.0/Windows-Preview-0.6.0-x64-Portable.zip)** · 4.4 MB | Want to try it without installing? Right-click the ZIP, choose **Extract All**, then open **WindowsPreview.exe** in the extracted folder. Keep the files together. |

**Open the app once to enable automatic launch at sign-in.** You can turn it off from the blue eye menu. Updating from 0.5.0? Quit the old copy and uninstall it before running the new installer. For a portable copy, turn off launch at sign-in before quitting and replacing the folder.

This [beta release](https://github.com/Med-Yassin-Ghaoui/WindowsFinder/releases/tag/v0.6.0) is unsigned, so Windows may show an **Unknown publisher** warning.

## Try it in your own folders

- **Pick your favorite photo.** Open your Pictures folder, select a photo and press **Space**. Use the arrow keys to compare shots. Scroll to zoom in and check the focus. Your originals stay untouched.
- **Find the right document.** Preview a PDF in Downloads and scroll through its pages before you attach it to an email. You can also read text files.
- **Check a video before sharing it.** Videos start with sound. Press **M** to mute or unmute or **K** to pause. Audio files play with sound right away.

## Common questions

### What if pressing Space does nothing?

Open **Windows Preview** first. Try a file saved on your PC in a File Explorer folder. The shortcut won't work on desktop icons or files stored only in the cloud.

Look for the **blue eye** near the clock. You may need to click the small up arrow. Click the eye to resume previews or switch to **Ctrl + Space** if another app already uses Space.

### Can it start when I turn on my PC?

Yes. Open Windows Preview once. It will start automatically the next time you sign in to Windows. To turn this off or back on, click the blue eye near the clock and choose **Launch at sign-in**.

### Can I preview RAW photos?

Yes. You can preview RAW photos from Sony, Canon, Nikon and other cameras when the file contains a compatible preview image. You can look through a shoot before deciding which photos to edit. If the camera didn't save a usable preview, you'll see file details instead.

### How do I remove it?

Click the blue eye and choose **Quit**. If you used the installer, go to **Settings → Apps → Installed apps → Windows Preview → Uninstall**. For the ZIP version, turn off launch at sign-in before quitting, then delete the extracted folder.

## More details

<details>
<summary>Camera RAW formats by brand (32 extensions)</summary>

Both downloads recognize **32 RAW file extensions**. Whether a photo can be displayed depends on the preview your camera saved.

| Camera | Formats |
| --- | --- |
| Sony | ARW, SR2, SRF |
| Canon | CR2, CR3, CRW |
| Nikon | NEF, NRW |
| Fujifilm | RAF |
| Panasonic | RW2, RAW |
| Olympus / OM System | ORF, ORI |
| Pentax | PEF, PTX |
| Leica | RWL, DNG |
| Phones and drones | DNG |
| Kodak | DCS, DCR, KDC, K25 |
| Other cameras | 3FR, FFF, IIQ, MOS, MEF, SRW, MRW, X3F, ERF, MDC, GPR |

The viewer uses the JPEG preview stored inside the RAW file. It leaves the original image data unchanged. Some cameras save only a small preview, so zooming in may show less detail than a photo editor.

</details>

<details>
<summary>Other file types and limits</summary>

- **Photos** include JPEG, PNG, BMP, the first frame of a GIF and the first page of a TIFF. WebP and HEIC depend on Windows support. Photos can be up to 32 megapixels and 256 MiB.
- **Video and audio** include MP4, MOV, MP3 and WAV when Windows can play them.
- **PDFs** open one page at a time. Password-protected files aren't supported.
- **Text and code** show the first 256 KiB. HTML appears as plain text.
- **Other files and folders** show available details.

</details>

<details>
<summary>All keyboard and mouse shortcuts</summary>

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
| I | Toggle file information, including source diagnostics for RAW files |
| Esc | Leave full screen or close the window |
| Space | Close the focused viewer |

</details>

## Install with PowerShell

<details>
<summary>Show optional installation commands</summary>

Paste this block into a regular PowerShell window for a fresh installation. It verifies the 0.6.0 installer checksum, installs for your account and starts Windows Preview. If you already installed a previous build, quit and uninstall it first.

```powershell
& {
    $ErrorActionPreference = 'Stop'
    $url = 'https://github.com/Med-Yassin-Ghaoui/WindowsFinder/releases/download/v0.6.0/Windows-Preview-0.6.0-x64-Setup.exe'
    $setup = Join-Path $env:TEMP "WindowsPreview-$([guid]::NewGuid()).exe"
    try {
        Invoke-WebRequest -UseBasicParsing -Uri $url -OutFile $setup
        if ((Get-FileHash $setup -Algorithm SHA256).Hash -ne '494CA6C751DCF65BB8AA5C45317F32AEAFC7A96330FDE81125AC357F40366D4F') {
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

</details>

<details>
<summary>For developers — build, test and contribute</summary>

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

For development builds that include RawChecks and tests/check_embedded.py only.

To check a mixed set of trusted originals that contain JPEG previews, run the following commands. RawChecks exercises the same dispatch as the viewer. The Python check reads the selected JPEG directly from the reported offset and compares dimensions and SHA-256. Test files are never bundled with the app.

~~~powershell
$rawFiles = @('C:\Photos\Test\shot.CR3', 'C:\Photos\Test\shot.NEF')
.\build\Release\RawChecks.exe @rawFiles
python tests/check_embedded.py build/Release/Inspect.exe @rawFiles
~~~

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

The Setup target embeds the MSI in a standalone EXE in `out`. Distribute only the EXE. Quit and remove an older test package before installing another build of the same version. See [PERFORMANCE.md](PERFORMANCE.md) for measurements and the regression checklist.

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

</details>
