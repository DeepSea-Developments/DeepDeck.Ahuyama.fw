"""USB fixture smoke test. Requires pyserial. Does not emit host keystrokes."""
import argparse, http.client, ipaddress
import json, time, re, serial
from serial.tools.list_ports import comports
import portal
from release_version import FIXTURE_VERSION
if not __debug__: raise RuntimeError("Assertions required")
args=argparse.ArgumentParser()
args.add_argument("--port",required=True)
transport=args.add_mutually_exclusive_group(required=True)
transport.add_argument("--ip")
transport.add_argument("--usb-only",action="store_true",
                       help="Check report generation and I2C fault isolation without joining Wi-Fi")
cfg=args.parse_args()
if cfg.ip:
    ip=ipaddress.IPv4Address(cfg.ip)
    assert ip.is_private and not ip.is_loopback and not ip.is_link_local
cookie=""
def get(path, body=None, expected=200):
    client=http.client.HTTPConnection(str(ip),timeout=10)
    try:
        global cookie
        client.request("POST" if body else "GET",path,body,{"Cookie":cookie} if cookie else {})
        response=client.getresponse()
        assert response.status==expected,(path,response.status)
        if expected!=200:
            response.read()
            return
        if path=='/api/pair':
            cookie=response.getheader("Set-Cookie").split(";")[0]
        return json.loads(response.read())
    finally:client.close()
def state():return get('/api/proximity')
if cfg.ip:
    assert get('/api/config')['FWVersion']==FIXTURE_VERSION
    assert not get('/api/health')['unlocked']
    get('/api/layers/layer_names',expected=403)
    get('/api/led/preview','{"mode":3}',expected=403)
    for endpoint in ('gestures','macros','layers/manage','undo','test'):
        get('/api/'+endpoint,'{}',expected=403)
    get('/api/profile',expected=403)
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
def reports_test():
    for start,end,name in [(0,16,'matrix'),(16,21,'left knob'),(21,26,'right knob'),(26,32,'gestures')]:
        for n in range(start,end):
            check(n,[(0,n+4,0),(0,0,0)])
            if n==0 and cfg.ip:
                time.sleep(.25)
                assert not state()['blanked']
                print('PASS wake state on first simulated input')
        print('PASS',name,end-start,'actions, expected press and release')
    check(32,[(0,4,0),(0,4,20),(0,4,0),(0,0,0)])
    print('PASS held key across left clockwise tap. 68 full 30-byte reports checked. BLE bypassed.')

with port:
    command('DD PING','DD FIXTURE 1')
    print('USB fixture ready')
    if cfg.usb_only:
        reports_test()
        # Test transfers use the isolated report queue even with a paired host.
        try:
            for mask in (1,2,3):
                command(f'DD I2C {mask}',f'DD I2C {mask}')
                time.sleep(2.2)
                reports_test()
                print('PASS report generation during I2C fault mask',mask)
        finally:
            command('DD I2C 0','DD I2C 0')
        time.sleep(2.2)
        reports_test()
        print('PASS post-fault reports. Visual and sensor recovery need separate checks.')
        raise SystemExit(0)
    port.write(b'DD PAIR\n')
    until=time.monotonic()+4
    while time.monotonic()<until:
        code=re.fullmatch(rb'DD CODE (\d{6})',port.readline().strip())
        if code:break
    else:raise RuntimeError("Temporary approval unavailable")
    login=json.dumps({'code':int(code[1]),'remember':False})
    assert get('/api/pair',login)['unlocked']
    try:
        get('/api/pair',login,expected=403)
        health=get('/api/health')
        assert health['unlocked'] and not health['trusted']
        # A setup address can have cookies from a different device. They
        # must neither grant access nor hide this deck's approval cookie.
        for valid in (False,True):
            token = cookie if valid else 'dd=' + '0'*64
            headers = dict(portal.RETURNING, Cookie=portal.RETURNING['Cookie']+'; '+token)
            status,_,raw=portal.get('/api/health', str(ip), headers, address=str(ip))
            assert status==200 and json.loads(raw)['unlocked']==valid
        print('PASS mobile headers with unrelated cookies and valid or invalid approval')
        saved=get('/api/led')
        get('/api/led/preview','{"mode":3,"speed":0}',expected=400)
        preview=get('/api/led/preview','{"mode":3,"speed":80,"S":50,"brightness":10}')
        assert preview['lightingQueued'] and not preview['saved']
        assert saved==get('/api/led') and health['revision']==get('/api/health')['revision']
        print('PASS private routes, temporary login, code reuse denied and Rainbow preview without saving')
        # Synthetic IDs exercise the capture mask even with no browser polling.
        assert get('/api/test','{"start":true}')['testing']
        try:
            for i in range(1,33):
                command(f'DD ID {i:02}',f'DD ID {i}')
            h=get('/api/health')
            assert h['testing'] and h['seen']==0xffffffff and (h['event']&63)==32
        finally:
            stopped=get('/api/test','{"start":false}')
        assert not stopped['testing'] and not stopped['seen'] and 'waves' not in stopped
        command('DD WAVE 1','DD WAVE 0')
        print('PASS capture of all 32 IDs between polls, clean exit, synthetic wave rejected')
        check(33,[])
        time.sleep(5.6)
        before=state()
        assert before['timeout']==4 and before['blanked'],before
        print('PASS idle blank state')
        reports_test()
    finally:
        assert not get('/api/lock','{}')['unlocked']
        get('/api/led',expected=403)
