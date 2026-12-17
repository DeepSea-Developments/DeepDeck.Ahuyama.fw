"""Check the image offline. Never open a device or write to flash."""
from pathlib import Path
from hashlib import sha256
import gzip
import sys

root=Path(__file__).resolve().parents[1]
firmware=Path(sys.argv[1]).read_bytes()
page=(root/'dist/deepdeck.html.gz').read_bytes()
assert gzip.decompress(page)==(root/'dist/deepdeck.html').read_bytes()
assert firmware.count(page)==1, 'Rebuild the firmware with the current Ahuyama page'
for marker in (b'Wi-Fi setup', b'Start setup', b'Stop setup', b'wifiSetupMenu', b'timeoutEditable'):
    assert marker in firmware, 'Missing device settings support'
assert b'/ahuyama.html\0' in firmware
assert b'/index.html\0' in firmware
assert b'/polyfills.' not in firmware and b'/runtime.' not in firmware
assert len(firmware)<=0x200000, 'Application exceeds the 2 MiB slot'
print('PASS one Ahuyama page, no legacy bundle')
print('page',len(page),'image',len(firmware),'free',0x200000-len(firmware),'bytes')
print('SHA-256',sha256(firmware).hexdigest())
