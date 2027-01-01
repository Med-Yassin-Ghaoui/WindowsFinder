"""Hidden-window timings and 500-file cancellation stress. Supply one real Sony .ARW."""
import argparse
import ctypes
import math
from pathlib import Path
import shutil
import statistics
import subprocess
import tempfile

parser = argparse.ArgumentParser(description=__doc__)
parser.add_argument("photo", type=Path)
parser.add_argument("--trials", type=int, default=50)
parser.add_argument("--build", type=Path, default=Path("build"))
args = parser.parse_args()
fixtures = args.build / "fixtures"
exe = args.build / "Release/RenderCheck.exe"
pdf = fixtures / "04 pages.pdf"
video = fixtures / "15 synthetic.mp4"
frequency = ctypes.c_longlong()
ctypes.windll.kernel32.QueryPerformanceFrequency(ctypes.byref(frequency))


def report(name, samples):
    values = sorted(samples)
    p95 = values[math.ceil(len(samples) * .95) - 1]
    print(f"{name}: n={len(samples)} median={statistics.median(samples):.2f} p95={p95:.2f} ms", flush=True)


def measure(path, n, cold=False):
    origin = ctypes.c_longlong()
    ctypes.windll.kernel32.QueryPerformanceCounter(ctypes.byref(origin))
    proc = subprocess.run([exe, path.resolve(), "--bench", str(n)], stdout=subprocess.PIPE,
                          text=True, timeout=10 + n * 4, check=True)
    rows = [line.split() for line in proc.stdout.splitlines() if line.startswith("draw ")]
    assert len(rows) == n
    for _, end, elapsed, close in rows:
        draw = (int(end) - origin.value) * 1000 / frequency.value if cold else float(elapsed)
        yield draw, float(close)


n = args.trials
assert 1 <= n <= 500
print("Sizes in bytes (ARW, PDF, MP4)", *(x.stat().st_size for x in (args.photo, pdf, video)), flush=True)
report("Fresh ARW process", [next(measure(args.photo, 1, True))[0] for _ in range(n)])
for label, file in (("Warm ARW", args.photo), ("PDF", pdf), ("H.264", video)):
    results = list(measure(file, n + 1))[1:]
    report(label, [r[0] for r in results])
    report(label + " close", [r[1] for r in results])

with tempfile.TemporaryDirectory(dir=args.build) as folder:
    inputs = [fixtures / f for f in ("01 landscape.jpg", "04 pages.pdf", "05 hello.txt",
              "15 synthetic.mp4", "06 source.html", "03 alpha.png", "02 portrait.jpg")]
    files = []
    for i in range(500):
        src = inputs[i % len(inputs)]
        dest = Path(folder) / f"{i:03}{src.suffix}"
        shutil.copyfile(src, dest)
        files.append(dest)
    subprocess.run([exe, files[0].resolve(), "--stress"], check=True, timeout=55)
    for file in files:
        file.rename(file.with_suffix(".done"))
    print("500 mixed requests and renames passed", flush=True)
