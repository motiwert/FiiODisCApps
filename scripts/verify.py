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
diff = [p for p in actual.keys() | expected.keys() if actual.get(p) != expected.get(p)]
if diff:
    sys.exit(f"Package differs from build: {sorted(diff)}")
print(f"Verified {published} ({len(actual)} files)")
