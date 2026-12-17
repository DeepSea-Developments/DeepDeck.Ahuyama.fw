"""Loopback-only bridge to Phoenix. The deck cookie stays in this process."""
import argparse
import http.client
from http.server import BaseHTTPRequestHandler, ThreadingHTTPServer
from http.cookies import SimpleCookie
import ipaddress
import json
from pathlib import Path
import re
import secrets

ROOT = Path(__file__).resolve().parents[1]
READ = re.compile(r'/api/(health|layers/layer_names|layers\?uuid=[a-zA-Z0-9_-]{1,36}|macros|behaviors|led|proximity|energy|display(?:\?builtin=1)?|profile)')
POST = {'/api/energy', '/api/display', '/api/pair', '/api/lock', '/api/led', '/api/led/preview', '/api/proximity','/api/test','/api/gestures','/api/undo','/api/profile','/api/layers','/api/layers/manage','/api/behaviors','/api/macros'}


class Bridge(BaseHTTPRequestHandler):
    def log_message(self,*args):
        pass

    def reply(self, status, data=b'', html=False, cookie=None):
        self.send_response(status)
        self.send_header('Content-Type','text/html; charset=utf-8' if html else ('application/octet-stream' if self.path=='/api/profile' else 'application/json'))
        self.send_header('Cache-Control','no-store')
        self.send_header('X-Frame-Options','DENY')
        self.send_header('Content-Length',str(len(data)))
        if html:
            self.send_header('Content-Encoding','gzip')
        if cookie is not None:
            self.send_header('Set-Cookie',f'{self.server.key}={cookie}; HttpOnly; SameSite=Strict; Path=/api; Max-Age={900 if cookie else 0}')
        self.end_headers()
        self.wfile.write(data)

    def dispatch(self):
        host=f'127.0.0.1:{self.server.server_port}'
        if self.headers.get('Host')!=host or self.headers.get('Sec-Fetch-Site','none') not in ('same-origin','none'):
            return self.reply(403)
        if self.command=='GET' and self.path in ('/','/index.html','/ahuyama.html'):
            return self.reply(200,(ROOT/'dist/deepdeck.html.gz').read_bytes(),True)
        if self.command=='GET':
            if not READ.fullmatch(self.path):return self.reply(404)
            payload=None
        else:
            if self.headers.get('Origin')!='http://'+host:return self.reply(403)
            if not ((self.command=='POST' and self.path in POST) or (self.command=='PUT' and self.path in ('/api/layers','/api/macros','/api/profile','/api/layers/restore'))):
                return self.reply(404)
            n=int(self.headers.get('Content-Length','0'))
            binary=self.path=='/api/profile'
            mime='application/octet-stream' if binary else 'application/json'
            if not 0<n<=8192 or self.headers.get_content_type()!=mime:return self.reply(400)
            payload=self.rfile.read(n)
            obj=None if binary else json.loads(payload)
            if self.path=='/api/macros':
                edit=set(obj) in ({'keycode','name','key'},{'keycode','name','key','program'})
                remove=self.command=='PUT' and set(obj)=={'keycode','remove'} and obj['remove'] is True
                if not (edit or remove):return self.reply(400)
            if self.path=='/api/pair' and obj.get('remember') is not False:return self.reply(400)
            if self.path.startswith('/api/led') and not set(obj)<={'mode','brightness','color','S','speed'}:return self.reply(400)
            if self.path=='/api/proximity' and not set(obj)<={'enabled','threshold','timeout'}:return self.reply(400)
        headers={'Content-Type':self.headers.get_content_type()}
        if 'If-Match' in self.headers:
            tag=self.headers['If-Match']
            if not re.fullmatch(r'"[0-9]{1,10}"',tag):return self.reply(400)
            headers['If-Match']=tag
        session=SimpleCookie(self.headers.get('Cookie','')).get(self.server.key)
        if session and self.server.sid and secrets.compare_digest(session.value,self.server.sid):
            headers['Cookie']=self.server.token
        connection=http.client.HTTPConnection(*self.server.device,timeout=7)
        sid=None
        try:
            connection.request(self.command,self.path,payload,headers)
            res=connection.getresponse()
            data=res.read(65536)
            if res.status==200 and self.path=='/api/pair':
                token=res.getheader('Set-Cookie','').split(';')[0]
                if not re.fullmatch('dd=[0-9a-fA-F]{64}',token):return self.reply(502)
                self.server.token=token
                self.server.sid=sid=secrets.token_hex(24)
            if res.status==200 and self.path=='/api/lock':
                self.server.token=self.server.sid=sid=''
            return self.reply(res.status,data,cookie=sid)
        finally:
            connection.close()

    def do_GET(self):
        self.connection.settimeout(10)
        try:self.dispatch()
        except (ValueError,AttributeError,TypeError):self.reply(400)
        except (http.client.HTTPException,OSError):self.reply(502)
    do_PUT=do_POST=do_GET


def server(device,port=0):
    srv=ThreadingHTTPServer(('127.0.0.1',port),Bridge)
    srv.device=device
    srv.key='ahuyama_'+str(srv.server_port)
    srv.sid=srv.token=''
    return srv


if __name__=='__main__':
    parser=argparse.ArgumentParser()
    parser.add_argument('address',type=ipaddress.IPv4Address)
    parser.add_argument('--port',type=int,default=4187)
    args=parser.parse_args()
    if not args.address.is_private or args.address.is_loopback or args.address.is_unspecified:
        parser.error('Use the LAN address shown by the deck.')
    with server((str(args.address),80),args.port) as srv:
        print(f'Ahuyama preview at http://127.0.0.1:{srv.server_port}/',flush=True)
        srv.serve_forever()
