"""Packaged OLED editor against a private simulated display and real PNG decoder."""
import copy
import struct
import zlib
from playwright.sync_api import sync_playwright
from test_editor import ROOT, layers, status, effects, wake, macros

def png(width=128,blank=False):
    def chunk(name,data):
        return struct.pack('>I',len(data))+name+data+struct.pack('>I',zlib.crc32(name+data))
    head=struct.pack('>IIBBBBB',width,64,8,0,0,0,0)
    row=bytes([0])+bytes([0 if blank or x%2 else 255 for x in range(width)])
    return b'\x89PNG\r\n\x1a\n'+chunk(b'IHDR',head)+chunk(b'IDAT',zlib.compress(row*64))+chunk(b'IEND',b'')

def test():
    display=dict(compact=False,contrast=80,icons=[0]*10)
    state=dict(status,unlocked=True,displaySettings=True,display=display)
    deck=copy.deepcopy(layers)
    deck['aa0001']['row0'][0]['name']='⌘A'
    deck['aa0001']['row0'][1]['name']='🦀'
    origin='http://display.invalid/'
    writes=[]
    fail=[]
    errors=[]
    art=None
    def route(r):
        nonlocal art
        req=r.request
        if not req.url.startswith(origin):return r.abort()
        path=req.url[len(origin):]
        if path=='':return r.fulfill(path=ROOT/'dist/deepdeck.html',content_type='text/html')
        if path=='api/health':return r.fulfill(json=state)
        if path=='api/layers/layer_names':return r.fulfill(json=dict(data=[{'uuid':u} for u in deck]))
        if path.startswith('api/layers?uuid='):return r.fulfill(json=deck[path.split('=')[1]])
        if path=='api/macros':return r.fulfill(json={'macros':macros})
        if path=='api/led':return r.fulfill(json=dict(effects[8],effects=list(effects.values())))
        if path=='api/proximity':return r.fulfill(json=wake)
        assert path in ('api/display','api/display?builtin=1'),path
        if req.method=='GET':
            custom=art is not None and '?' not in path
            return r.fulfill(json=dict(custom=custom,bitmap=art if custom else '0f'*1024))
        assert req.headers.get('if-match')=='"'+str(state['revision'])+'"'
        data=req.post_data_json
        op=data.pop('op')
        if fail and op=='save':return r.fulfill(status=fail.pop(),json={})
        writes.append((op,data))
        if op=='save':
            state.update(revision=state['revision']+1,display=data)
        elif op=='artwork':art=data['bitmap']
        elif op=='builtin':art=None
        else:assert op=='preview'
        return r.fulfill(json=state)

    with sync_playwright() as pw:
        browser=pw.chromium.launch(channel='chrome',headless=True)
        p=browser.new_page(viewport=dict(width=1366,height=800),service_workers='block')
        p.route('**/*',route)
        p.on('pageerror',lambda e:errors.append(str(e)))
        p.set_default_timeout(8000)
        def button(text):return p.get_by_role('button',name=text,exact=True)
        def click(text):
            button(text).click()
            p.locator('.shell:not([inert])').wait_for()
        def width():
            assert p.evaluate('document.documentElement.scrollWidth <= innerWidth+1')
            assert p.locator('dialog[open]').evaluate('d=>d.scrollWidth<=d.clientWidth+1')
        def pick(data):
            p.get_by_label('Startup PNG').set_input_files(dict(name='logo.png',mimeType='image/png',buffer=data))
        try:
            p.goto(origin)
            p.locator('.glass path[transform]').wait_for()
            assert '?' in p.locator('.glass').text_content()
            click('Device')
            click('Edit dashboard')
            assert p.get_by_text('Unsupported characters',exact=False).count()==1
            for w in (1366,390,320):
                p.set_viewport_size(dict(width=w,height=680))
                width()
            contrast=p.get_by_label('OLED contrast')
            with p.expect_response('**/api/display'):
                contrast.fill('10')
            assert writes[-1]==('preview',dict(contrast=10))
            click('Cancel')
            assert writes[-1]==('preview',dict(contrast=0)) and state['display']==display
            click('Edit dashboard')
            p.get_by_role("combobox",name="Layout").select_option(label='Compact')
            p.get_by_label('Layer icon').select_option(label='Command')
            p.get_by_label('Preview layer').select_option(label='Studio')
            p.get_by_label('Layer icon').select_option(label='Music')
            contrast.fill('60')
            fail.append(500)
            click('Save display')
            assert contrast.input_value()=='60' and not state['display']['compact']
            click('Save display')
            assert state['display']==dict(compact=True,contrast=60,icons=[5,1]+[0]*8)
            p.reload()
            p.locator('.glass').get_by_text('Layer 02').wait_for()
            click('Device')
            click('Edit dashboard')
            click('Restore original dashboard')
            click('Save display')
            assert state['display']==display
            click('Startup logo')
            width()
            for bad in (b'broken',png(64),png(blank=True),bytes(65537)):
                pick(bad)
                p.locator('dialog[open] [role=alert]').wait_for()
                assert button('Save logo').is_disabled() and not art
            pick(png())
            p.get_by_text('New artwork.',exact=False).wait_for()
            click('Save logo')
            assert art=='aa'*1024
            click('Startup logo')
            with p.expect_download() as download:p.get_by_text('Download PNG').click()
            assert download.value.path().read_bytes()[:8]==b'\x89PNG\r\n\x1a\n'
            click('Restore built-in')
            click('Cancel')
            assert art=='aa'*1024
            click('Startup logo')
            click('Restore built-in')
            click('Save logo')
            assert art is None and not errors,errors
            print('PASS OLED glyphs, live contrast, cancel, retry, layouts, icons, PNG validation, preview, download and restore, 320–1366 px')
        except Exception:
            print(ascii(p.locator('body').inner_text()[-1150:]),errors)
            raise
        finally:browser.close()

if __name__=='__main__':test()
