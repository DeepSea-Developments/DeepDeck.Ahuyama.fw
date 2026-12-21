"""Produce a deterministic app-only archive from a validated owner image."""
import argparse
import hashlib
import json
from pathlib import Path
import subprocess
import sys
from zipfile import ZipFile, ZipInfo, ZIP_DEFLATED

from release_version import VERSION

root = Path(__file__).resolve().parents[1]
parser = argparse.ArgumentParser()
parser.add_argument('image', type=Path)
parser.add_argument('output', type=Path)
args = parser.parse_args()
image = args.image.read_bytes()
subprocess.run([sys.executable, str(root / 'tests/image.py'), 'owner', str(args.image)], check=True)
if args.image.read_bytes() != image:
    raise RuntimeError('Image changed during validation')
name = f'DeepDeck-{VERSION}'
manifest = {
    'schema': 1,
    'version': VERSION,
    'project': 'DeepDeck Ahuyama',
    'chip': 'esp32',
    'type': 'application-only',
    'file': name + '.bin',
    'bytes': len(image),
    'app_sha256': hashlib.sha256(image).hexdigest(),
    'editor_sha256': hashlib.sha256((root / 'web-ahuyama/dist/deepdeck.html.gz').read_bytes()).hexdigest(),
}
files = {
    name + '.bin': image,
    'manifest.json': (json.dumps(manifest, indent=2) + '\n').encode(),
    'README.md': (root / 'docs' / f'v{VERSION}.md').read_bytes(),
}
files['SHA256SUMS'] = ''.join(
    f'{hashlib.sha256(data).hexdigest()}  {path}\n' for path, data in files.items()
).encode()
args.output.mkdir(parents=True, exist_ok=True)
archive = args.output / (name + '.zip')
with ZipFile(archive, 'w') as package:
    for path, data in files.items():
        info = ZipInfo(path)
        info.create_system = 3
        info.external_attr = 0o100644 << 16
        package.writestr(info, data, compress_type=ZIP_DEFLATED)
with ZipFile(archive) as package:
    if package.namelist() != list(files) or any(package.read(k) != v for k, v in files.items()):
        raise RuntimeError('Archive round trip failed')
# The outer checksum covers the downloads. The inner list covers extracted files.
digest = hashlib.sha256(archive.read_bytes()).hexdigest()
metadata = dict(manifest, archive=archive.name, archive_bytes=archive.stat().st_size,
                archive_sha256=digest)
raw = (json.dumps(metadata, indent=2) + '\n').encode()
(args.output / 'manifest.json').write_bytes(raw)
(args.output / 'SHA256SUMS').write_bytes(
    f'{digest}  {archive.name}\n{hashlib.sha256(raw).hexdigest()}  manifest.json\n'.encode()
)
print(archive.name, digest)
