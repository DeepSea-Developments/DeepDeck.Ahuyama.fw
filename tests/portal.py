"""Read-only checks while joined to a DeepDeck setup hotspot. No redirects followed."""
from http.client import HTTPConnection
import gzip
import json
import secrets
import socket
import struct

AP = '192.168.4.1'
LOCATION = 'http://' + AP + '/setup'


def get(path, host=AP):
    connection = HTTPConnection(AP, timeout=15)
    try:
        connection.request('GET', path, headers={'Host':host})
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
    assert status['version'] in ('0.6.2-b2','0.6.2-b2T') and not status['unlocked']
    code,_,page = get('/setup')
    assert code == 200 and b'DeepDeck' in gzip.decompress(page)
    assert get('/api/networks')[0] == 403
    assert get('/api/not-a-route')[0] == 404
    for path in ('/', '/generate_204', '/hotspot-detect.html', '/connecttest.txt'):
        code,location,_ = get(path, 'check.invalid')
        assert code == 302 and location == LOCATION
    resolve(1)
    resolve(28)
    print('PASS setup page, private networks, HTTP probes and AP-only DNS')


if __name__=='__main__':
    check()
