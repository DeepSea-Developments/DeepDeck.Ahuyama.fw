"""Run the packaged editor against a loopback-only deck. No physical device needed."""
from http.server import BaseHTTPRequestHandler, ThreadingHTTPServer
import json
import struct
import threading
import zlib
from playwright.sync_api import sync_playwright
from test_editor import ROOT, layers, status, effects, wake, macros

def profile(revision,version=2):
    # Minimal envelope. Firmware tests cover semantic validation of the inner data.
    size={1:4228,2:4368,3:7520,4:7584}[version]
    b=bytearray(size)
    struct.pack_into('<4I2B',b,0,0x31445044,version,size,revision,len(layers),len(macros))
    struct.pack_into('<I',b,size-4,zlib.crc32(b[:-4]))
    return bytes(b)

def test():
    state=dict(status,unlocked=True,profileBytes=4368)
    errors=[]
    posts=[]
    class Mock(BaseHTTPRequestHandler):
        corrupt=False
        def log_message(self,*args):pass
        def reply(self,value,code=200,kind='application/json'):
            payload=value if isinstance(value,bytes) else json.dumps(value).encode()
            self.send_response(code)
            self.send_header('Content-Type',kind)
            self.send_header('Content-Length',str(len(payload)))
            self.end_headers()
            self.wfile.write(payload)
        def do_GET(self):
            if self.path=='/':return self.reply((ROOT/'dist/deepdeck.html').read_bytes(),kind='text/html; charset=utf-8')
            path=self.path[5:]
            if path=='health':return self.reply(state)
            if path=='layers/layer_names':
                return self.reply(dict(data=[{'uuid':u} for u in layers]))
            if path.startswith('layers?uuid='):return self.reply(layers[path.split('=')[1]])
            if path=='macros':return self.reply({'macros':macros})
            if path=='led':return self.reply(dict(effects[8],effects=list(effects.values())))
            if path=='proximity':return self.reply(wake)
            if path=='profile':
                blob=profile(state['revision'],{4228:1,4368:2,7520:3,7584:4}[state['profileBytes']])
                if Mock.corrupt:blob=blob[:-1]+bytes([blob[-1]^1])
                return self.reply(blob,kind='application/octet-stream')
            return self.reply({},404)
        def do_POST(self):
            data=self.rfile.read(int(self.headers.get('Content-Length',0)))
            posts.append((self.command,self.path,self.headers.get('If-Match'),data))
            if self.path=='/api/profile' and self.command=='POST':
                version,_,revision=struct.unpack_from('<III',data,4)
                return self.reply(dict(version=version,revision=revision,layers=len(layers),
                    names=[v['name'] for v in layers.values()],macros=len(macros),brightness=68))
            return self.reply({},403)
        do_DELETE=do_PUT=do_POST

    with ThreadingHTTPServer(('127.0.0.1',0),Mock) as server,sync_playwright() as pw:
        threading.Thread(target=server.serve_forever,daemon=True).start()
        origin=f'http://127.0.0.1:{server.server_port}/'
        browser=pw.chromium.launch(channel='chrome',headless=True)
        p=browser.new_page(viewport=dict(width=390,height=844),service_workers='block')
        p.set_default_timeout(9000)
        p.on('pageerror',lambda e:errors.append(str(e)))
        p.route('**/*',lambda r:r.continue_() if r.request.url.startswith(origin) else r.abort())
        def button(text):return p.get_by_role('button',name=text,exact=True)
        def open_history():
            p.goto(origin)
            p.locator('nav').get_by_role('button',name='Device',exact=True).click()
            p.get_by_text('Snapshot history',exact=True).click()
        rows=p.locator('.record')
        def save():
            button('Save snapshot').click()
            rows.first.get_by_text(f"Revision {state['revision']} ·",exact=False).wait_for()
        try:
            for revision in range(1,7):
                state.update(revision=revision,profileBytes=4228 if revision==2 else 4368 if revision<5 else 7520 if revision==5 else 7584)
                open_history()
                save()
            open_history()
            rows.nth(4).wait_for()
            assert rows.count()==5 and 'Revision 6' in rows.first.inner_text() and 'Revision 2' in rows.last.inner_text()
            assert 'Firmware '+state['version'] in rows.last.inner_text()
            assert p.evaluate('document.documentElement.scrollWidth<=innerWidth+1')
            with p.expect_download() as dl:
                rows.last.get_by_role('button',name='Download',exact=True).click()
            assert dl.value.path().read_bytes()==profile(2,1)
            with p.expect_download() as current:
                rows.first.get_by_role('button',name='Download',exact=True).click()
            assert current.value.path().read_bytes()==profile(6,3)
            assert not posts
            rows.last.get_by_role('button',name='Preview snapshot').click()
            p.locator('dialog[open]').get_by_role('button',name='Cancel',exact=True).click()
            assert posts==[('POST','/api/profile','"6"',profile(2,1))]
            print('PASS five-entry limit, reload, v1 download and exact preview without restore',flush=True)

            rows.last.get_by_role('button',name='Delete').click()
            rows.last.get_by_role('button',name='Cancel').click()
            assert rows.count()==5
            rows.last.get_by_role('button',name='Delete').click()
            rows.last.get_by_role('button',name='Confirm delete').click()
            p.get_by_text('4 / 5 saved',exact=True).wait_for()
            open_history()
            p.get_by_text('4 / 5 saved',exact=True).wait_for()
            assert rows.count()==4 and 'Revision 3' in rows.last.inner_text()
            Mock.corrupt=True
            button('Save snapshot').click()
            p.locator('.banner').filter(has_text='Invalid profile.').wait_for()
            Mock.corrupt=False
            assert rows.count()==4
            # Simulate malformed local data and exhausted browser quota in this clean context only.
            p.evaluate("""()=>new Promise((resolve,reject)=>{
                const req=indexedDB.open('deepdeck-history',1)
                req.onsuccess=()=>{
                  const db=req.result,tx=db.transaction('snapshots','readwrite')
                  tx.objectStore('snapshots').add({time:'bad',bytes:'not an array'})
                  tx.oncomplete=()=>{db.close();resolve()}
                  tx.onabort=reject
                }
            })""")
            open_history()
            rows.first.get_by_text('Damaged snapshot.',exact=False).wait_for()
            assert rows.first.get_by_role('button').count()==1
            rows.first.get_by_role('button',name='Delete').click()
            button('Confirm delete').click()
            p.get_by_text('4 / 5 saved',exact=True).wait_for()
            state['revision']=7
            open_history()
            save()
            p.get_by_text('5 / 5 saved',exact=True).wait_for()
            p.evaluate("""()=>{IDBObjectStore.prototype.add=()=>{throw new DOMException('full','QuotaExceededError')}}""")
            button('Save snapshot').click()
            p.get_by_text('Browser storage is full.',exact=False).wait_for()
            open_history()
            rows.nth(4).wait_for()
            assert rows.count()==5 and 'Revision 7' in rows.first.inner_text() and 'Revision 3' in rows.last.inner_text()
            p.add_init_script("Object.defineProperty(window,'indexedDB',{get(){throw new DOMException('blocked','SecurityError')}})")
            open_history()
            p.get_by_text('History unavailable.',exact=False).wait_for()
            assert button('Download backup').is_enabled()
            assert len(posts)==1 and not errors,errors
            print('PASS delete confirmation, corrupt profile, malformed record, quota and storage disabled',flush=True)
        finally:
            browser.close()
            server.shutdown()

if __name__=='__main__':test()
