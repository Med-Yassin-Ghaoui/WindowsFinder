# Windows Preview 0.5.0 test report

## Download candidate measurements

The unsigned x64 MSI is 4,395,008 bytes. Its 12 installed files total 5,802,749 bytes before allocation overhead, installer cache and temporary space. The two executables and libraw.dll extracted from the MSI matched the Release binaries by SHA-256.

The running Release tray averaged 1.35 MiB private working set and peaked at 1.36 MiB sampled over 45.17 seconds with no viewer. No CPU time was measurable during this short interval. Repeat with tests/idle.ps1 for 300 seconds before general release.

Standalone Preview.exe extracted from the MSI, one fresh process per synthetic input, approximately four seconds including startup. Private resident memory sampled approximately every 50 ms using psutil USS. CPU is process CPU time divided by four seconds and eight logical processors. Figures are estimates from single runs, excluding GPU memory and shared pages. They do not predict sustained playback or Explorer navigation.

| Input | Peak sampled private MiB | Approx. total CPU |
| --- | ---: | ---: |
| 800 × 500 JPEG | 22 | 3.6% |
| 6000 × 4000 solid-color JPEG | 297 | 3.5% |
| Two-page PDF | 160 | 3.8% |
| 640 × 360 synthetic MP4 | 96 | 4.3% |

Windows 11 x64 Release, Intel Core i7-1165G7, Iris Xe, 1920 × 1080, Balanced power plan. Local files with the normal operating system cache. No cache purge. The viewer decodes the embedded JPEG on every ARW opening. This benchmark does not use the adjacent-file cache.

## Timing results

50 measured trials per row. Values in milliseconds. The fresh test starts the clock before launching a new RenderCheck process. Warm tests reuse one process and its graphics factories, recreate the window and worker, and discard the first run. The end point is the first completed Direct2D draw with content in a hidden viewer, including an actual decoded video frame. Close measures the Space handler through window destruction and player release. It excludes the later idle timeout.

| Input | Bytes | Median draw | p95 draw | Median close | p95 close |
| --- | ---: | ---: | ---: | ---: | ---: |
| Fresh process, Sony ARW | 24,746,752 | 151.19 | 205.60 | — | — |
| Warm, Sony ARW | 24,746,752 | 64.13 | 95.19 | 1.72 | 2.41 |
| Warm, two-page PDF | 25,435 | 235.01 | 281.80 | 2.12 | 3.20 |
| Warm, H.264 MP4 with silent AAC | 560,767 | 387.66 | 481.91 | 14.72 | 19.58 |

These are component measurements. They exclude Explorer and display composition. The full key-down-to-visible p95, audio silence with audible content and prefetched adjacent target still require separate measurement. A live test of immediate Space after Explorer selection succeeded on 15/15 attempts across five types. The three MP4 openings took 453–651 ms to reach the foreground, so the 500 ms end-to-end goal is still open.

An earlier M5 resident, before the shortcut timing adjustment, averaged 0.036% of one CPU core over 300.77 seconds with no viewer active. Private working set averaged 1.84 MiB and peaked at 2.00 MiB sampled every five seconds. Recheck idle on the final build before release.

## Stress and cleanup

500 unique temporary files from seven generated inputs in groups of five. The first four loads in each group were superseded after 2 ms. The fifth was drawn and checked twice to detect stale results. All 100 groups passed, exclusive read after clearing passed, the process exited with code 0 and all 500 renames succeeded. Handle counts sampled at 100-file intervals were 980, 1050, 979, 997 and 989. Private committed memory was 243, 236, 232, 232 and 250 MiB. This run shows no monotonic increase. It does not rule out slower leaks. The mixed workload uses the real viewer load queue, separate from the live Explorer arrow tests.

Earlier stress runs reached the final draw and then spun in the last thread during driver unload. Repeated instruction samples landed in igd10um64xe.dll. Both software and hardware rendering reproduced the issue. After a normal close, viewer object destruction, worker joins and COM shutdown, finishViewer bypasses DLL detach if Windows.Data.Pdf.dll and the affected Intel driver are both still loaded. This applies to the read-only viewer and renderer test only. The tray separately bounds the lifetime of its own retired child. Check again on another driver before broad distribution.

## Repeat on Windows

From the project root, build Release, generate fixtures including H.264 as described in [README.md](README.md#test-and-package), then use a local trusted ARW. Run the interactive test only when it can briefly take focus. Run the idle test with all previews closed.

~~~powershell
ctest --test-dir build -C Release --output-on-failure
.\build\Release\RenderCheck.exe 'build/fixtures/01 landscape.jpg' --formats
python tests/benchmark.py 'C:\Photos\Test\sample.ARW'
.\tests\rapid.ps1 -Rounds 3
.\tests\idle.ps1
~~~

## Regression checklist

- [x] Camera source hashes across nine ARWs and damaged samples, portrait and landscape fit, rotation, zoom, fullscreen and controls.
- [x] JPEG, PDF, text, inert HTML and video from Explorer, including immediate Space, held Space, Esc, selection restoration and rapid arrow reversals.
- [x] Synthetic playback, frame changes, mute, seek, pause, media release, two-page PDF and damaged-file fallback.
- [x] Per-user MSI install and uninstall, Start shortcut, installed file checks, absence of an automatic sign-in entry, isolated Run key enable/disable and foreign-entry protection.
- [x] Mixed stress, cleanup, rename and component timing.
- [x] Settings defaults and saving the alternate shortcut, pause/resume, duplicate launch, simulated TaskbarCreated notification and fresh source rebuild.
- [ ] Live Ctrl+Space. The test stopped before input because the disposable folder did not have foreground focus. Plain Space was restored.
- [ ] End-to-end performance targets with at least 50 keyboard trials each, adjacent prefetch timing and another idle sample on the latest resident.
- [ ] Physical reboot and sign-in with user opt-in, Windows Startup control, real Explorer restart, sleep/resume and another graphics driver.
- [ ] Repeat multi-tab, multiwindow, multi-selection, rename/search/address bar and shortcut conflict tests on M5.
- [ ] Real camera clips and audible playback, protected PDFs, optional codecs, multiple DPI settings and HDR.
