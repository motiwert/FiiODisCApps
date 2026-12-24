"""Compare uncompressed contents so ZIP timestamps do not affect verification."""
import json
import sys
from zipfile import ZipFile

app, built, published = sys.argv[1:]
prefix = f"apps/{app}/"

def contents(path):
    with ZipFile(path) as archive:
        files = [n for n in archive.namelist() if not n.endswith("/")]
        if len(set(files)) != len(files):
            sys.exit(f"Duplicate entries in {path}")
        return {name: archive.read(name) for name in files}

actual, expected = contents(built), contents(published)
manifest = json.loads(actual[prefix + "app.json"])
if manifest["executable"] != app or actual[prefix + app][:6] != b"\x7fELF\x01\x01":
    sys.exit(f"Unexpected executable in {built}")
if app == "trainer":
    for so in ("libtrainerhq.so", "libmp3lame.so.0"):
        data = actual.get(prefix + so, b"")
        # ELF32 little-endian MIPS: e_flags contains EF_MIPS_NAN2008 (0x400).
        if len(data) < 52 or data[:6] != b"\x7fELF\x01\x01" or int.from_bytes(data[18:20], "little") != 8 or not (int.from_bytes(data[36:40], "little") & 0x400):
            sys.exit(f"Trainer export library does not use the firmware's NaN2008 ABI: {so}")
diff = [p for p in actual.keys() | expected.keys() if actual.get(p) != expected.get(p)]
if diff:
    sys.exit(f"Package differs from build: {sorted(diff)}")
print(f"Verified {published} ({len(actual)} files)")
