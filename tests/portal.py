"""Read-only checks while joined to a DeepDeck setup hotspot. No redirects followed."""
from http.client import HTTPConnection
import gzip
from release_version import VERSION, FIXTURE_VERSION
import json
import secrets
import socket
import struct

AP = '192.168.4.1'
LOCATION = 'http://' + AP + '/setup'


# Captive browsers send substantially more than HTTPConnection's default
# Host and Accept-Encoding. Keep both the probe and the subsequent requests
# above the old 512-byte limit, with room for cookies on the numeric origin.
MOBILE = {
    'User-Agent': ('Mozilla/5.0 (iPhone; CPU iPhone OS 18_0 like Mac OS X) '
                   'AppleWebKit/605.1.15 (KHTML, like Gecko) Version/18.0 '
                   'Mobile/15E148 Safari/604.1'),
    'Accept': 'text/html,application/xhtml+xml,application/xml;q=0.9,image/avif,image/webp,*/*;q=0.8',
    'Accept-Encoding': 'gzip, deflate',
    'Accept-Language': 'en-US,en;q=0.9,es;q=0.8',
    'Cache-Control': 'max-age=0',
    'Pragma': 'no-cache',
    'Priority': 'u=0, i',
    'Upgrade-Insecure-Requests': '1',
    'Sec-Fetch-Dest': 'document',
    'Sec-Fetch-Mode': 'navigate',
    'Sec-Fetch-Site': 'none',
    'Sec-Fetch-User': '?1',
    'Connection': 'close',
}
ANDROID = {
    **MOBILE,
    'User-Agent': ('Mozilla/5.0 (Linux; Android 14; Mobile; wv) AppleWebKit/537.36 '
                   '(KHTML, like Gecko) Version/4.0 Chrome/130.0.0.0 Mobile Safari/537.36'),
    'Sec-CH-UA-Mobile': '?1',
    'Sec-CH-UA-Platform': '"Android"',
    'X-Requested-With': 'com.android.captiveportallogin',
}
RETURNING = {**MOBILE, 'Referer': LOCATION, 'Cookie': 'sample=' + 'a'*1152}


def get(path, host=AP, headers=None, *, address=AP):
    connection = HTTPConnection(address, timeout=15)
    try:
        connection.request('GET', path, headers={'Host':host, **(headers or {})})
        response = connection.getresponse()
        return response.status, response.getheader('Location'), response.read()
    finally:
        connection.close()


def resolve(kind):
    tx = secrets.randbits(16)
    header = struct.pack('!6H', tx, 0x100, 1, 0, 0, 0)
    question = b'\x05check\x07invalid\x00' + struct.pack('!HH', kind, 1)
    with socket.socket(socket.AF_INET,socket.SOCK_DGRAM) as client:
        client.settimeout(4)
        client.connect((AP,53))
        client.send(header + question)
        data = client.recv(512)
    ident,flags,asked,answers,extra,additional = struct.unpack('!6H',data[:12])
    assert ident == tx and flags & 0x800f == 0x8000 and asked == 1
    assert data[12:12+len(question)] == question and not extra and not additional
    if kind == 1:
        assert answers == 1 and data[-4:] == socket.inet_aton(AP)
    else:
        assert not answers


def check():
    if not __debug__:
        raise RuntimeError('Assertions required')
    code,_,data = get('/api/health')
    assert code == 200, 'Join the DeepDeck setup hotspot first'
    status = json.loads(data)
    assert status['version'] in (VERSION, FIXTURE_VERSION) and not status['unlocked']
    code,_,page = get('/setup')
    assert code == 200 and b'DeepDeck' in gzip.decompress(page)
    assert get('/api/networks')[0] == 403
    assert get('/api/not-a-route')[0] == 404
    for path in ('/', '/generate_204', '/hotspot-detect.html', '/connecttest.txt'):
        code,location,_ = get(path, 'check.invalid')
        assert code == 302 and location == LOCATION
    # Only the Host header changes. Both probes go directly to the ESP32.
    for path,host,headers in [('/hotspot-detect.html', 'captive.apple.com', MOBILE),
                              ('/generate_204', 'connectivitycheck.gstatic.com', ANDROID)]:
        code,location,_ = get(path, host, headers)
        assert (code,location) == (302,LOCATION), ('mobile probe',path,code)
    code,_,mobile_page = get('/setup', headers=RETURNING)
    assert code == 200 and mobile_page == page, ('mobile setup',code)
    code,_,data = get('/api/health', headers=RETURNING)
    assert code == 200 and not json.loads(data)['unlocked'], ('mobile status',code)
    assert get('/api/networks', headers=RETURNING)[0] == 403
    print('PASS mobile probe, setup, status and approval gate with large headers')
    resolve(1)
    resolve(28)
    print('PASS setup page, private networks, HTTP probes and AP-only DNS')


if __name__=='__main__':
    check()
