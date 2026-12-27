"""Build a single TF card ZIP from the seven published app packages."""
from pathlib import Path
from zipfile import ZipFile, ZIP_DEFLATED
from hashlib import sha256

root = Path(__file__).resolve().parents[1]
packages = {
    "recorder": "Recorder-TF.zip",
    "trainer": "Trainer-Plus-TF.zip",
    "plasma": "Visualizations-TF.zip",
    "files": "Files-TF.zip",
    "theremin": "Theremin-TF.zip",
    "toolbox": "Toolbox-TF.zip",
    "systemtools": "System-Tools-TF.zip",
}
dest = root / "downloads"
dest.mkdir(exist_ok=True)
bundle = dest / "DISC-Apps.zip"
paths = []
with ZipFile(bundle, "w", ZIP_DEFLATED) as output:
    for app, filename in packages.items():
        path = root / f"fiio-disc-{app}" / "downloads" / filename
        paths.append(path)
        with ZipFile(path) as package:
            for entry in package.infolist():
                if entry.is_dir():
                    continue
                if not entry.filename.startswith(f"apps/{app}/") or ".." in entry.filename.split("/"):
                    raise ValueError(entry.filename)
                output.writestr(entry, package.read(entry))
paths.append(bundle)
with (dest / "SHA256SUMS").open("w") as sums:
    for path in paths:
        print(sha256(path.read_bytes()).hexdigest(), path.relative_to(root), sep="  ", file=sums)
