"""Check Inspect's chosen JPEG against the original bytes for any supported RAW.

Run with Inspect.exe and one or more known-good camera files. No writes to
the source files. Use compare.py for independent Sony TIFF offset checks.
"""
import hashlib
from pathlib import Path
import re
import subprocess
import sys
import tempfile

from compare import jpeg_size


def verify(exe, sample):
    proc = subprocess.run([exe, str(sample)], capture_output=True, timeout=30)
    log = proc.stdout.decode("utf-8", errors="replace")
    if proc.returncode:
        raise AssertionError(log)
    selected = re.search(r"chosen=(\d+) jpeg=(\d+)x(\d+) orientation=(\d+) native=(\d+)x(\d+)", log)
    assert selected, log
    index, width, height, orientation, w, h = map(int, selected.groups())
    assert 1 <= orientation <= 8
    assert (w, h) == ((height, width) if orientation >= 5 else (width, height))
    verified = {}
    with sample.open("rb") as source:
        for match in re.finditer(r"candidate=(\d+) offset=(\d+) bytes=(\d+) jpeg=(\d+)x(\d+) verified", log):
            key, offset, length, x, y = map(int, match.groups())
            assert 0 < offset and 64 <= length <= 32 * 1024 * 1024
            source.seek(offset)
            data = source.read(length)
            assert len(data) == length and jpeg_size(data) == (x, y)
            if f"candidate={key} rejected=" not in log:
                verified[key] = (x * y, hashlib.sha256(data).hexdigest())
    area, digest = verified[index]
    assert area == width * height == max(a for a, _ in verified.values())
    assert f"sha256={digest}" in log
    return w, h


if __name__ == "__main__":
    if len(sys.argv) < 3 or not __debug__:
        sys.exit("Usage: python tests/check_embedded.py build/Release/Inspect.exe photo.CR2 photo.NEF ...")
    exe = sys.argv[1]
    for number, name in enumerate(sys.argv[2:], 1):
        path = Path(name)
        width, height = verify(exe, path)
        print(number, path.suffix, width, height, "verified")
    with tempfile.TemporaryDirectory() as folder:
        for ext in (".CR3", ".nef", ".DNG", ".rw2", ".RAF"):
            path = Path(folder) / ("invalid" + ext)
            path.write_bytes(b"invalid RAW data")
            test = subprocess.run([exe, str(path)], capture_output=True, timeout=10)
            assert test.returncode == 1 and b"error=" in test.stdout and b"chosen=" not in test.stdout
        print("Malformed RAW inputs rejected")
