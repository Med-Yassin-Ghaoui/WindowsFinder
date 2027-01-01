# Windows Preview 0.6.0 for Windows 11 x64

This early test build lets you select a local file in File Explorer and press **Space** to preview it. It supports photos, 32 camera RAW extensions when the file contains a usable JPEG preview, PDFs, text and media supported by your Windows codecs. Video starts with sound. Audio files play immediately.

## Portable ZIP

Choose **Windows-Preview-0.6.0-x64-Portable.zip**, quit any running copy, select **Extract All** and open **WindowsPreview.exe**. Keep the folder together. Both downloads are unsigned and enable launch at sign-in on first use. Turn it off from the blue eye menu before moving or deleting the portable folder.

## Install

1. This EXE is unsigned. Only use a copy from a source you trust. Compare its SHA-256 with the value supplied by the publisher through a trusted channel. Stop if the values differ or your device blocks installation.
2. If you already have a test build, quit it from the tray and uninstall it first. This removes saved preferences.
3. Double-click **Windows-Preview-0.6.0-x64-Setup.exe**. Choose **OK** to install and **Yes** to open Windows Preview. You can also open it from Start. This build enables launch at sign-in on first use. You can disable it from the tray.

## Try it

Select a local JPEG, press Space, then use the arrow keys to change files. Press Space again to close. Try a PDF and a short video. The viewer may stay in memory for 15 seconds after closing.

The app uses a Windows keyboard hook to detect Space in Explorer. Use the blue eye in the notification area to pause shortcuts, switch to Ctrl+Space, adjust settings or quit. Cloud placeholders, desktop icons and password-protected PDFs are unsupported.

## Remove or report a problem

Quit from the tray, then go to **Settings > Apps > Installed apps > Windows Preview > Uninstall**.

Send the person who gave you this build your Windows version, file type and dimensions, steps to reproduce, and what happened. Leave personal paths and private files out of the report.
