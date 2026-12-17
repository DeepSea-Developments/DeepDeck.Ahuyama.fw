"""Check an ESP-IDF app before publishing a local build artifact."""
from pathlib import Path
import hashlib, sys
if not __debug__:raise RuntimeError("Assertions required")
root=Path(__file__).resolve().parents[1]
name=sys.argv[1]
assert name in ('beta','beta-test')
image=Path(sys.argv[2]).read_bytes()
fixture=name=='beta-test'
assert image[0]==233 and len(image)<=0x200000
assert hashlib.sha256(image[:-32]).digest()==image[-32:]
assert (b'0.6.2-b2T\0' if fixture else b'0.6.2-b2\0') in image
for marker in [b'DD CODE ',b'DD PAIR',b'DD LINK REQUEST',b'DD NEXT',b'DD FIXTURE 1',b'DD RUN ',b'DD SIM ',b'DD ID ',b'DD BLE ',b'DD FORGET',b'DD FORGOT ',b'DD FRAME ',b'DD HOTSPOT ',b'DD AP\0',b'DD NOIP',b'DD REJECT',b'DD NET TEST',b'DD WIFI DROPPED']:
    assert (marker in image)==fixture,marker
assert b'DD USB setup' not in image
assert (root/'main/beta_web.bin').read_bytes() in image
print(name,len(image),'bytes,',0x200000-len(image),'bytes free. SHA-256',hashlib.sha256(image).hexdigest())
