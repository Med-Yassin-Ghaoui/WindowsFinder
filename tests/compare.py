"""Read-only comparison for little-endian ILCE-7M3 ARWs. No external packages."""
from pathlib import Path
import hashlib
import re
import statistics
import struct
import subprocess
import sys
import tempfile


def sha(data):
    return hashlib.sha256(data).hexdigest()


def tags(data, offset):
    count, = struct.unpack_from('<H', data, offset)
    entries = memoryview(data)[offset+2:offset+2+12*count]
    return {t: value for t, kind, n, value in struct.iter_unpack('<HHII', entries) if n == 1}


def jpeg_size(jpeg):
    assert jpeg.startswith(b'\xff\xd8')
    pos = 2
    while pos < len(jpeg):
        assert jpeg[pos] == 255
        marker, length = struct.unpack_from('>BH', jpeg, pos+1)
        if marker in (192, 193, 194):
            height, width = struct.unpack_from('>HH', jpeg, pos+5)
            return width, height
        assert length >= 2 and marker != 218
        pos += 2 + length
    raise ValueError('No frame header')


def run(path, code=0):
    p = subprocess.run([sys.argv[1], str(path)], capture_output=True, text=True, timeout=20)
    assert p.returncode == code, (p.stdout, p.stderr)
    return p.stdout


def verify(path, destructive_cases=False):
    original = path.read_bytes()
    assert original[:4] == b'II*\0'
    first = tags(original, struct.unpack_from('<I', original, 4)[0])
    offset, length = first[513], first[514]
    jpeg = original[offset:offset+length]
    w, h = jpeg_size(jpeg)
    exif = tags(original, first[34665])
    angle = first.get(274, 1)
    native = f'{h}x{w}' if angle >= 5 else f'{w}x{h}'
    log = run(path)
    assert 'ILCE-7M3' in log and 'sha256='+sha(jpeg) in log, log
    assert f'jpeg={w}x{h} orientation={angle} native={native}' in log, log
    assert sha(path.read_bytes()) == sha(original)
    print(path.name, f'{exif[40962]}x{exif[40963]}', 'match', log.split('chosen=')[1].splitlines()[0])
    if destructive_cases:
        # Change only temporary copies. Never send the original path to a writer.
        with tempfile.TemporaryDirectory() as tmp:
            test = Path(tmp) / 'damaged copy.arw'
            damaged = bytearray(original)
            damaged[offset+2:offset+8] = bytes(6)
            test.write_bytes(damaged)
            fallback = run(test)
            assert 'jpeg=160x120' in fallback.split('chosen=')[1], fallback
            print('Fallback:', fallback.split('chosen=')[1].splitlines()[0])
            small = re.search(r'offset=(\d+) bytes=\d+ jpeg=160x120', fallback)
            start = int(small[1])
            damaged[start+2:start+8] = bytes(6)
            test.write_bytes(damaged)
            assert 'error=No embedded JPEG available' in run(test, 1)
            print('No usable JPEG: passed')
            test.write_bytes(b'not a real ARW')
            assert 'error=' in run(test, 1)
            print('Invalid container: passed')
    return [float(re.search(key + r'=([\d.]+)', log)[1])
            for key in ('extract_ms', 'decode_ms', 'total_ms')]


if __name__ == '__main__':
    if len(sys.argv) < 3 or not __debug__:
        sys.exit('Usage: python tests/compare.py build/Release/Inspect.exe sample.ARW [...]')
    times = [verify(Path(name), i == 0) for i, name in enumerate(sys.argv[2:])]
    for key, values in zip(('extract', 'decode', 'total'), zip(*times)):
        print(f'{key}: median {statistics.median(values):.3f} ms ({min(values)} to {max(values)})')
