"""USB fixture smoke test. Requires pyserial. Does not emit host keystrokes."""
import argparse, http.client, ipaddress
import json, time, re, serial
from serial.tools.list_ports import comports
if not __debug__: raise RuntimeError("Assertions required")
args=argparse.ArgumentParser()
args.add_argument("--port",required=True)
args.add_argument("--ip",required=True)
cfg=args.parse_args()
ip=ipaddress.IPv4Address(cfg.ip)
assert ip.is_private and not ip.is_loopback and not ip.is_link_local
def get(path):
    client=http.client.HTTPConnection(str(ip),timeout=5)
    try:
        client.request("GET",path)
        response=client.getresponse()
        assert response.status==200
        return json.loads(response.read())
    finally:client.close()
def state():return get('/api/proximity')
assert get('/api/config')['FWVersion']=='0.6.2-b2T'
assert any(p.device==cfg.port and p.vid==0x10c4 and p.pid==0xea60 for p in comports())
port=serial.Serial(port=None,baudrate=115200,timeout=.15,write_timeout=.4)
port.port=cfg.port
port.dtr=port.rts=False
port.open()
port.reset_input_buffer()
def command(cmd,ack):
    port.write((cmd+'\n').encode())
    until=time.monotonic()+3
    reports=[]
    while time.monotonic()<until:
        line=port.readline().strip()
        if line==ack.encode():return reports
        m=re.fullmatch(rb'DD REPORT (\d+) ([a-f0-9]{60})',line)
        if m:
            assert int(m[1])==int(cmd[-2:])
            reports.append(bytes.fromhex(m[2].decode()))
    raise RuntimeError('USB timeout '+cmd)
def check(n,expected):
    reports=command(f'DD SIM {n:02}',f'DD LOOPED {n:02}')
    assert [bytes([m,0,a,b])+bytes(26) for m,a,b in expected]==reports,(n,reports,expected)
with port:
    command('DD PING','DD FIXTURE 1')
    print('USB fixture ready')
    check(33,[])
    time.sleep(5.6)
    before=state()
    assert before['timeout']==4 and before['blanked'],before
    print('PASS idle blank state')
    for start,end,name in [(0,16,'matrix'),(16,21,'left knob'),(21,26,'right knob'),(26,32,'gestures')]:
        for n in range(start,end):
            check(n,[(0,n+4,0),(0,0,0)])
            if n==0:
                time.sleep(.25)
                assert not state()['blanked']
                print('PASS wake state on first simulated input')
        print('PASS',name,end-start,'actions, expected press and release')
    check(32,[(0,4,0),(0,4,20),(0,4,0),(0,0,0)])
    print('PASS held key across left clockwise tap. 68 full 30-byte reports checked. BLE bypassed.')
