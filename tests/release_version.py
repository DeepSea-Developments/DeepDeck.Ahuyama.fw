from pathlib import Path
import re

VERSION = (Path(__file__).resolve().parents[1] / 'version.txt').read_text().strip()
if not re.fullmatch(r"[0-9]+\.[0-9]+\.[0-9]+(?:-rc[0-9]+)?", VERSION):
    raise ValueError("Expected a release or RC version in version.txt")
FIXTURE_VERSION = VERSION + 'T'
