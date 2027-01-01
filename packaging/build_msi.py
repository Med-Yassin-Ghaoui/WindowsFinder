"""Build the Windows Preview per-user test installer with x64 CPython 3.9-3.12."""
import argparse
from hashlib import sha256
import os
from pathlib import Path
from uuid import UUID, uuid5

import msilib as m
from msilib import schema, sequence

ROOT = Path(__file__).resolve().parents[1]
PRODUCT = "{E8878506-FB26-4C5E-88E8-73233603CC68}"
VERSION = "0.6.0"
UPGRADE = "{6F2B1BDD-E9DE-40BE-A46E-1DF2006EC8DC}"
ARCHIVE_SHA256 = "4e2213a0b10e32199a30b9114a61376cdb40f94df861262b4a6dca659701276b"


def crt_directory():
    for base in ("ProgramFiles(x86)", "ProgramFiles"):
        vs = Path(os.environ[base]) / "Microsoft Visual Studio/2022"
        matches = sorted(vs.glob("*/VC/Redist/MSVC/*/x64/Microsoft.VC143.CRT"))
        if matches:
            return matches[-1]
    raise SystemExit("Supply --crt with the VS 2022 x64 Microsoft.VC143.CRT redistributable folder.")


def build(folder, crt):
    release = folder / "Release"
    libraw = folder / "LibRaw-0.22.3"
    archive = folder / "LibRaw-0.22.3-Win64.zip"
    if not m.AMD64 or sha256(archive.read_bytes()).hexdigest() != ARCHIVE_SHA256:
        raise SystemExit("Requires x64 Python and the pinned LibRaw archive.")
    if (release / "libraw.dll").read_bytes() != (libraw / "bin/libraw.dll").read_bytes():
        raise SystemExit("Rebuild the Release target to refresh libraw.dll.")
    files = [release / name for name in ("WindowsPreview.exe", "Preview.exe", "libraw.dll")]
    files += [crt / name for name in ("msvcp140.dll", "msvcp140_atomic_wait.dll",
                                      "vcruntime140.dll", "vcruntime140_1.dll")]
    files += [libraw / name for name in ("COPYRIGHT", "LICENSE.CDDL", "LICENSE.LGPL")]
    files += [archive, ROOT / "packaging/NOTICE.txt", ROOT / "LICENSE"]
    for file in files:
        if not file.is_file():
            raise SystemExit(f"Missing {file}")
    out = ROOT / "out" / f"Windows-Preview-{VERSION}-x64.msi"
    out.parent.mkdir(exist_ok=True)
    db = m.init_database(str(out), schema, "Windows Preview", PRODUCT, VERSION, "Windows Preview")
    summary = db.GetSummaryInformation(4)
    summary.SetProperty(m.PID_WORDCOUNT, 10)  # compressed, no elevation required
    summary.SetProperty(m.PID_PAGECOUNT, 500)
    summary.Persist()
    for table in sequence.tables:
        # The default Python UI sequence references dialogs which aren't in this MSI.
        rows = [row for row in getattr(sequence, table) if row[2] > 0]
        m.add_data(db, table, rows)
    m.add_data(db, "Property", [("UpgradeCode", UPGRADE), ("ARPNOMODIFY", "1"),
                                ("INSTALLLEVEL", "1")])
    m.add_data(db, "CustomAction", [("SetInstallLocation", 51, "ARPINSTALLLOCATION", "[INSTALLDIR]")])
    m.add_data(db, "InstallExecuteSequence", [("SetInstallLocation", "NOT Installed", 1050)])
    m.add_data(db, "LaunchCondition", [
        ("Installed OR (VersionNT64 AND NOT ALLUSERS)", "Install for the current user on Windows x64.")])
    m.add_data(db, "Directory", [
        ("TARGETDIR", None, "SourceDir"),
        ("LocalAppDataFolder", "TARGETDIR", "."),
        ("Programs", "LocalAppDataFolder", "Programs"),
        ("INSTALLDIR", "Programs", "WINPRE~1|Windows Preview"),
        ("ProgramMenuFolder", "TARGETDIR", ".")])
    m.add_data(db, "Feature", [("Main", None, "Windows Preview", None, 1, 1, "INSTALLDIR", 0)])
    cab = m.CAB("preview.cab")
    for i, file in enumerate(files, 1):
        name = file.name
        seq, logical = cab.append(str(file), name, None)
        component = "C_" + logical
        guid = "{" + str(uuid5(UUID(UPGRADE), name)).upper() + "}"
        m.add_data(db, "Component", [(component, guid, "INSTALLDIR", 256, None, logical)])
        m.add_data(db, "FeatureComponents", [("Main", component)])
        m.add_data(db, "File", [(logical, component, f"WP{i:04}|{name}", file.stat().st_size,
                                None, None, 512, seq)])
        if name == "WindowsPreview.exe":
            m.add_data(db, "Shortcut", [("PreviewLink", "ProgramMenuFolder", "WINPRE~1|Windows Preview",
                component, f"[#{logical}]", None, "Start the File Explorer preview shortcut",
                None, None, None, 1, "INSTALLDIR")])
            # Remove a Run value only when its command matches this installation.
            m.add_data(db, "CustomAction", [("RemoveOwnStartup", 18, logical, "--remove-startup")])
            m.add_data(db, "InstallExecuteSequence", [
                ("RemoveOwnStartup", 'Installed AND REMOVE~="ALL" AND ?C_WindowsPreview.exe=3', 3200)])
            m.add_data(db, "Registry", [
                ("DeletePreferences", 1, r"Software\WindowsPreview\Preferences", "-", None, component)])
    cab.commit(db)
    db.Commit()
    print(out, out.stat().st_size, "bytes", len(files), "files")


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--build", type=Path, default=ROOT / "build")
    parser.add_argument("--crt", type=Path)
    args = parser.parse_args()
    build(args.build.resolve(), args.crt or crt_directory())
