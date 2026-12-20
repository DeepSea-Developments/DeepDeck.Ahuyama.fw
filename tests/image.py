"""Check an ESP-IDF app before publishing a local build artifact."""
from pathlib import Path
import gzip, hashlib, sys
from release_version import VERSION, FIXTURE_VERSION
if not __debug__:raise RuntimeError("Assertions required")
root=Path(__file__).resolve().parents[1]
name=sys.argv[1]
assert name in ('owner','fixture')
image=Path(sys.argv[2]).read_bytes()
fixture=name=='fixture'
# Smallest known Ahuyama app slot is 1500 KiB. Never let growth go unnoticed.
capacity = 1500 * 1024
assert image[0]==233 and len(image)<=capacity
assert image[12:14] == bytes(2), 'Expected original ESP32'
assert image[23] == 1, 'Missing appended digest'
assert hashlib.sha256(image[:-32]).digest()==image[-32:]
version=(FIXTURE_VERSION if fixture else VERSION).encode()
assert image[32:36]==bytes.fromhex('3254cdab')
assert image[48:80].split(b'\0')[0]==version
assert image[80:112].split(b'\0')[0]==b'DeepDeck'
assert version+b'\0' in image[288:]
assert b'DDA1 SAFE' not in image
# Standard USB-powered builds keep the Device Information and HID slots.
# Changing these silently can break the report handles cached by old hosts.
for label in (b'DeepDeck Ahuyama', b'DeepSea Developments', b'DeepDeck HID reports'):
    assert label+bytes(1) in image, label
for marker in [b'DD BOOK',b'DD ABORT',b'DD WORD ',b'DD HOSTS ',b'DD REJOIN ',b'DD MENU ',b'DD BACK ',b'DD CODE ',b'DD PAIR',b'DD LINK REQUEST',b'DD NEXT',b'DD FIXTURE 1',b'DD RUN ',b'DD SIM ',b'DD ID ',b'DD BLE ',b'DD FORGET',b'DD FORGOT ',b'DD FRAME ',b'DD HOTSPOT ',b'DD AP\0',b'DD NOIP',b'DD REJECT',b'DD NET TEST',b'DD WIFI DROPPED',b'DD I2C ',b'DD I2CBOOT ',b'DD LIGHT ',b'DD STACK ',b'DD WAVE ',b'DD SENSOR ']:
    assert (marker in image)==fixture,marker
assert b'DD USB setup' not in image
page=(root/'web-ahuyama/dist/deepdeck.html.gz').read_bytes()
assert VERSION.encode() in gzip.decompress(page)
assert 0<len(page)<=96*1024 and image.count(page)==1
assert b'/ahuyama.html\0' in image and b'/index.html\0' in image
assert b'/polyfills.' not in image and b'/runtime.' not in image
print(name,len(image),'bytes,',capacity-len(image),'bytes free in smallest tested slot. SHA-256',hashlib.sha256(image).hexdigest())
