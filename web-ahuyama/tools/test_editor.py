"""Exercise the packaged page and real bridge against a simulated Phoenix API."""
import json
import copy
import threading
import time
from http.server import BaseHTTPRequestHandler, ThreadingHTTPServer
from playwright.sync_api import sync_playwright
from preview import ROOT,server

knob=dict(cw=173,ccw=174,single_press=172,long_press=500,double_press=401)
gestures=dict(up=81,down=82,left=80,right=79,near=171,far=0)
layers={}
for i,name in enumerate(['Studio','Editing video','Numpad','Another layer']):
    layer=dict(name=name,active=i!=3,layer_color='#4da5ff',gesture_map=gestures,
               left_encoder_map=knob,right_encoder_map=knob)
    for n,names in enumerate([['Copy','Paste','Cut','Save'],['Undo','Redo','Find','Switch'],
                               ['Left','Up','Down','Right'],['Prev','Play','Next','Mute']]):
        layer['row'+str(n)]=[dict(name=s,color=['#ffbb52','#47dcff','#bf90ff','#64e6b2'][n],
            key_code=[[500,501,502,503],[504,505,506,507],[80,82,81,79],[169,171,168,172]][n][j]) for j,s in enumerate(names)]
    layers[f'aa000{i}']=layer
macros=[dict(name=n,keycode=500+i,key=[224,k,0]) for i,(n,k) in enumerate(zip(
    ['Copy','Paste','Cut','Save','Undo','Redo','Find','Switch','CustomMacro'],[6,25,27,22,29,28,9,43,10]))]
status=dict(version=(ROOT.parent/'version.txt').read_text().strip(),loginRequired=True,bluetooth=True,hotspot=False,
            layers=len(layers),layer=1,revision=2,macros=len(macros),errors=0,profileBytes=4,network='Studio Wi-Fi',ip='192.168.1.14',
            rssi=-58,channel=6,wifiSetupMenu=True)
effects={i:dict(mode=i,brightness=68,S=70,speed=128,color='#47dcff') for i in range(15) if i not in (6,7)}
wake=dict(enabled=True,supported=True,min=5,max=40,threshold=11,timeout=60,timeoutEditable=True,hand_near=12,noise_floor=9)
previews=[]
writes=[]
class Device(BaseHTTPRequestHandler):
    approved=False
    mode=8
    fail=False
    hold=threading.Event()
    saving=threading.Event()
    overlap=False
    def log_message(self,*args):pass
    def reply(self,value,code=200,cookie=None):
        self.send_response(code)
        if cookie:self.send_header('Set-Cookie',cookie)
        self.end_headers()
        self.wfile.write(json.dumps(value).encode())
    def do_GET(self):
        authenticated=Device.approved and self.headers.get('Cookie')=='dd='+'a'*64
        path=self.path[5:]
        raw=self.rfile.read(int(self.headers.get('Content-Length','0')))
        body=raw if path=='profile' else json.loads(raw or b'{}')
        if path=='health':return self.reply(dict(status,unlocked=authenticated))
        if path=='pair':
            if body!={'code':123456,'remember':False}:return self.reply({},403)
            Device.approved=True
            return self.reply({'unlocked':True},cookie='dd='+'a'*64+'; HttpOnly; Path=/api')
        if not authenticated:return self.reply({},403)
        if path=='lock':
            Device.approved=False
            return self.reply({'unlocked':False})
        if path=='layers/layer_names':return self.reply({'data':[{'uuid':u} for u in layers]})
        if path.startswith('layers?uuid='):return self.reply(layers[path.split('=')[1]])
        if path=='macros':return self.reply({'macros':macros})
        if path=='led' and self.command=='GET':return self.reply(dict(effects[Device.mode],effects=list(effects.values())))
        if path=='led/preview':
            if Device.saving.is_set():Device.overlap=True
            previews.append(body)
            return self.reply(dict(lightingQueued=True,saved=False))
        if path=='proximity' and self.command=='GET':return self.reply(wake)
        if path=='test':
            status.update(testing=body['start'],event=0,seen=0,testSeconds=60)
            return self.reply(dict(status,unlocked=True))
        if path=='profile' and self.command=='GET':return self.reply(1234)
        if self.headers.get('If-Match')!='"%d"'%status['revision']:return self.reply({},412)
        if path=='profile' and self.command=='POST':
            if body!=b'1234':return self.reply({},400)
            return self.reply(dict(names=['Studio'],layers=1,macros=2,brightness=60,version=2))
        if path in ('profile','layers/restore','undo'):
            status['revision']+=1
            writes.append((path,body))
            return self.reply({'saved':True})
        if Device.fail:return self.reply({},500)
        writes.append(copy.deepcopy(body))
        status['revision']+=1
        if path=='led':
            if Device.hold.is_set():
                Device.saving.set()
                time.sleep(.4)
                Device.saving.clear()
                Device.hold.clear()
            Device.mode=body.get('mode',Device.mode)
            effects[Device.mode].update(body)
            return self.reply(dict(body,lightingQueued=True))
        if path=='proximity':
            wake.update(body)
            return self.reply(wake)
        if path=='layers' and self.command=='PUT':
            uuid=body.pop('uuid')
            layers[uuid]=body
            return self.reply({'saved':True,'uuid':uuid})
        self.reply({},400)
    do_POST=do_PUT=do_GET

def hotspot_test(browser):
    # Intercept the entire origin, including navigation. Never send a real credential.
    origin='http://ahuyama.invalid/'
    saved=[]
    activity=[]
    approved=False
    hotspot=True
    info=dict(current='AHUYAMA',saved=[],hostname='deepdeck',effective='',limit=4,nearby=[],scanning=False,setupControl=True)
    p=browser.new_page(viewport={'width':320,'height':700},service_workers='block')
    p.set_default_timeout(5000)
    def route(r):
        nonlocal approved
        req=r.request
        if not req.url.startswith(origin):return r.abort()
        path=req.url[len(origin):]
        if path in ('','setup'):return r.fulfill(path=ROOT/'dist/deepdeck.html',content_type='text/html')
        if path=='api/pair':
            assert req.post_data_json=={'code':111222,'remember':False}
            approved=True
            return r.fulfill(json={'unlocked':True})
        if not approved:
            assert path=='api/health'
            return r.fulfill(json=dict(status,unlocked=False))
        if path=='api/health':return r.fulfill(json=dict(status,hotspot=hotspot,wifiNetworks=True,
            ip='192.168.4.1' if hotspot else '192.168.2.2',unlocked=True,rssi=None))
        if path=='api/networks':
            if req.method=='GET':return r.fulfill(json=info)
            body=req.post_data_json
            activity.append(body)
            if body['action']=='scan':info.update(nearby=[dict(ssid='Studio 2.4',rssi=-44)])
            if body['action']=='rename':info.update(hostname=body['hostname'],effective=body['hostname']+'-2')
            if body['action']=='forget':
                assert body['confirm']
                info['saved'].remove(body['ssid'])
            return r.fulfill(json={'ok':True})
        if path=='api/layers/layer_names':return r.fulfill(json=dict(data=[{'uuid':u} for u in layers]))
        if path.startswith('api/layers?uuid='):return r.fulfill(json=layers[path.split('=')[1]])
        if path=='api/macros':return r.fulfill(json={'macros':macros})
        if path=='api/led':return r.fulfill(json=dict(effects[Device.mode],effects=list(effects.values())))
        if path=='api/proximity':return r.fulfill(json=dict(wake,timeoutEditable=False))
        if path=='api/connect' and req.method=='POST':
            saved.append(req.post_data_json)
            return r.fulfill(json={'testing':True})
        return r.abort()
    p.route('**/*',route)
    def click(s):p.get_by_role('button',name=s,exact=True).first.click()
    p.goto(origin+'setup')
    p.locator('.code input').wait_for()
    assert not p.get_by_label('Password',exact=True).count()
    assert not p.get_by_text('Remember this browser').count()
    p.locator('.code input').fill('111222')
    click('Connect')
    p.get_by_label('Network name',exact=True).fill('Test')
    p.get_by_label('Password',exact=True).fill('example-only')
    assert p.evaluate('document.documentElement.scrollWidth<=innerWidth+1')
    click('Stop setup')
    click('Cancel')
    assert activity==[{'action':'active'}]
    click('Stop setup')
    p.get_by_role('dialog').get_by_role('button',name='Stop setup').click()
    p.get_by_text('Setup stopped').wait_for()
    assert activity[-1]=={'action':'stop','confirm':True} and not saved
    p.goto(origin)
    click('Device')
    assert not p.locator('select').count()
    name=p.get_by_label('Network name',exact=True)
    password=p.get_by_label('Password',exact=True)
    name.fill('é'*16)
    password.fill('example-only')
    assert p.get_by_text('Connect to Wi-Fi',exact=True).is_disabled()
    name.fill('Mock network')
    assert p.evaluate('document.documentElement.scrollWidth<=innerWidth+1')
    click('Connect to Wi-Fi')
    click('Cancel')
    assert not saved
    click('Connect to Wi-Fi')
    click('Test & connect')
    p.get_by_text('Checking Wi-Fi').wait_for()
    assert saved==[{'ssid':'Mock network','pass':'example-only'}]
    assert not p.evaluate('Object.keys(localStorage).length')
    hotspot=False
    info.update(current='Studio Wi-Fi',saved=['Studio Wi-Fi','Work','Older'],effective='deepdeck',result='rejected')
    p.reload()
    click('Device')
    p.get_by_text('The last network test failed.',exact=False).wait_for()
    p.locator('summary').filter(has_text='Local address').click()
    host=p.get_by_label('Hostname',exact=True)
    host.fill('Upper.case')
    assert p.get_by_role('button',name='Save hostname').is_disabled()
    host.fill('deepdeck-office')
    click('Save hostname')
    p.get_by_role('link',name='deepdeck-office-2.local').wait_for()
    p.locator('summary').filter(has_text='Manage networks').click()
    click('Scan nearby networks')
    p.get_by_text('-44 dBm').click()
    assert name.input_value()=='Studio 2.4' and not password.input_value()
    click('Forget Studio Wi-Fi')
    p.get_by_text('The deck will disconnect and try',exact=False).wait_for()
    click('Cancel')
    click('Forget Older')
    click('Forget')
    p.get_by_text('Manage networks · 2/4',exact=False).wait_for()
    assert info['saved']==['Studio Wi-Fi','Work']
    assert p.evaluate('document.documentElement.scrollWidth<=innerWidth+1')
    click('Connect')
    click('Test & connect')
    p.get_by_text('Checking Wi-Fi').wait_for()
    assert saved[-1]=={'ssid':'Work'}
    p.close()
    print('PASS mobile portal approval, setup stop, byte limits, scan, .local rename, forget and saved switch')

def test():
    layers['aa0001']['name']='12345678901234'
    macros[-1]['key']=list(range(4,16))
    with ThreadingHTTPServer(('127.0.0.1',0),Device) as mock,server(mock.server_address) as bridge,sync_playwright() as pw:
        for srv in (mock,bridge):threading.Thread(target=srv.serve_forever,daemon=True).start()
        browser=pw.chromium.launch(channel='chrome',headless=True)
        p=browser.new_page(viewport={'width':1366,'height':768},service_workers='block')
        p.set_default_timeout(5500)
        errors=[]
        p.on('pageerror',lambda e:errors.append(str(e)))
        p.on('console',lambda msg:print(msg.text[:140]) if msg.type=='warning' else None)
        url='http://127.0.0.1:'+str(bridge.server_port)+'/'
        p.route('**/*',lambda r:r.continue_() if r.request.url.startswith(url) else r.abort())
        def click(s):p.get_by_role('button',name=s,exact=True).first.click()
        def connect():
            p.locator('.code input').fill('123456')
            click('Connect')
            p.locator('.pcb').wait_for()
        def shot(name):p.screenshot(path=ROOT/'dist'/(name+'.png'),full_page=True)
        def scan(name):
            for w,h in [(320,640),(360,740),(390,844),(430,932),(779,900),(780,840),(820,1060),(1024,768),(1366,768)]:
                p.set_viewport_size(dict(width=w,height=h))
                p.wait_for_timeout(50)
                assert p.evaluate('document.documentElement.scrollWidth<=innerWidth+1'),(name,w)
                if name!='device':assert p.locator('.key').count()==16
                assert not p.evaluate('''[...document.querySelectorAll('nav button,.mode,.cta,.neutral')].some(b=>b.clientWidth&&b.scrollWidth>b.clientWidth+2)'''), (name,w)
                if w in (390,1366):shot(name+str(w))
        try:
            expected=status['version']
            try:
                status['version']='0.6.2-b2'
                p.goto(url)
                p.locator('main').get_by_text('This editor requires Phoenix '+expected+' firmware.',exact=True).wait_for()
                assert not writes and not p.locator('.pcb').count()
                status['version']=expected+'T'
                p.reload()
                p.locator('.code input').wait_for()
            finally:
                status['version']=expected
            print('PASS incompatible firmware refused, fixture recognized')
            p.goto(url)
            p.locator('.code input').wait_for()
            shot('login')
            connect()
            assert not writes
            assert p.locator('.layers button').nth(1).get_attribute('aria-pressed')=='true'
            scan('home')
            def position():
                return p.locator('.pcb').bounding_box()
            title=p.locator('.layer-title')
            assert title.text_content()=='12345678901234'
            assert title.evaluate('''e=>{
                const ctx=document.createElement('canvas').getContext('2d')
                ctx.font=getComputedStyle(e).font
                return e.getBBox().width<=128 && 26-ctx.measureText(e.textContent).actualBoundingBoxAscent>=16
            }''')
            assert p.locator('.glass text').count()==19
            click('Enlarge OLED')
            panel=p.get_by_role('dialog',name='OLED preview')
            assert panel.locator('.layer-title').text_content()=='12345678901234'
            assert panel.locator('svg').bounding_box()['width']>400
            shot('oled')
            panel.get_by_role('button',name='Close').click()
            panel.wait_for(state='hidden')
            anchor=position()
            click('Keymap')
            assert position()==anchor
            for term,target in [('Command','Super'),('right Windows','Right Super'),('Option','Alt'),('right option','Right Alt')]:
                p.get_by_label('Search actions').fill(term)
                assert p.get_by_role('button',name=target,exact=True).is_visible()
            p.get_by_label('Search actions').fill('')
            click('Filter macros')
            entry=p.locator('button:has(.shortcut)').filter(has_text='CustomMacro')
            assert ' + '.join('ABCDEFGHIJKL') in entry.inner_text()
            assert entry.evaluate('(e)=>e.scrollHeight<=e.clientHeight+1 && e.scrollWidth<=e.clientWidth+1')
            click('All')
            click('Gesture sensor')
            assert p.locator('.wave-grid button').count()==6 and position()==anchor
            click('left knob')
            assert p.locator('.motions button').count()==5 and position()==anchor
            click('Home')
            assert position()==anchor
            print('PASS anchored illustration across Home, Keymap, sensor and knobs')
            p.locator('.layers button').first.click()
            status['revision']+=1
            p.evaluate("document.dispatchEvent(new Event('visibilitychange'))")
            p.get_by_text('Updated from the deck',exact=True).wait_for()
            assert p.locator('.layers button').first.get_attribute('aria-pressed')=='true'
            assert not writes
            print('PASS remote refresh preserves the selected layer without writes',flush=True)
            assert 'On deck' in p.locator('.layers button').nth(1).inner_text()
            def synced():
                p.get_by_text('Saved on deck',exact=True).wait_for()
            assert not p.get_by_role('button',name='Apply',exact=True).count()
            with p.expect_response(url+'api/led/preview'):
                p.get_by_label('Brightness').evaluate("""el=>{
                  for(let i=0;i<120;i++){
                    el.value=String(i===119?42:i%101)
                    el.dispatchEvent(new Event('input',{bubbles:true}))
                  }
                }""")
            assert not writes
            synced()
            assert 1<=len(previews)<=3 and previews[-1]=={'brightness':42}
            print('PASS Home 120 inputs,',len(previews),'previews, one commit',flush=True)
            assert writes==[{'brightness':42}]
            p.locator('.key').first.click()
            scan('map')
            click('Mouse')
            assert not p.get_by_role('button',name='Scroll left',exact=True).is_enabled()
            click('Lights')
            assert not p.get_by_role('button',name='Toggle lights',exact=True).is_enabled()
            status['mouseV2']=True
            status['lightingShortcuts']=True
            p.reload()
            p.locator('.layers button').first.click()
            p.locator('.key').first.click()
            p.get_by_label('Layer color').fill('#abcdef')
            p.get_by_label('Key color').fill('#ff00aa')
            before=copy.deepcopy(layers['aa0000'])
            p.get_by_label('Search actions').fill('CustomMacro')
            click('CustomMacro')
            label=p.get_by_label('Key label')
            label.fill('ééééé')
            assert label.input_value()=='ééé'
            label.fill('New')
            click('right knob')
            p.locator("button[data-motion=long_press]").click()
            click('Volume up')
            click('Mouse')
            assert p.locator('.actions button').count()==16
            p.locator('.key').nth(1).click()
            click('Mouse')
            click('Fast pointer')
            click('left knob')
            p.locator("button[data-motion=cw]").click()
            click('Scroll right')
            p.locator("button[data-motion=ccw]").click()
            click('Scroll left')
            p.locator('.key').nth(2).click()
            click('Lights')
            assert p.locator('.actions button').count()==7
            click('Next effect')
            click('right knob')
            for motion,action in [('cw','Brightness up'),('ccw','Brightness down'),('single_press','Toggle lights')]:
                p.locator(f"button[data-motion={motion}]").click()
                click(action)
            click('Home')
            click('Cancel')
            Device.fail=True
            click('Save edits')
            p.locator('.banner[role=alert]').wait_for()
            assert len(writes)==1
            Device.fail=False
            click('Save edits')
            p.get_by_text('Up to date').wait_for()
            before['layer_color']='#abcdef'
            before['row0'][0].update(name='New',key_code=508,color='#ff00aa')
            before['row0'][1].update(name='Fast',key_code=255)
            before['row0'][2].update(name='NextFX',key_code=421)
            before['left_encoder_map']=dict(knob,cw=252,ccw=251)
            before['right_encoder_map']=dict(knob,long_press=173,cw=423,ccw=424,single_press=420)
            assert writes[-1]==dict(before,uuid='aa0000')
            p.reload()
            p.locator('.layers button').first.click()
            p.locator('.key').first.click()
            assert label.input_value()=='New'
            p.locator('.key').nth(1).click()
            assert label.input_value()=='Fast'
            click('left knob')
            p.locator("button[data-motion=ccw]").click()
            p.locator('.current').get_by_text('Scroll left',exact=True).wait_for()
            p.locator('.key').nth(2).click()
            assert label.input_value()=='NextFX'
            click('right knob')
            p.locator("button[data-motion=cw]").click()
            p.locator('.current').get_by_text('Brightness up',exact=True).wait_for()
            print('PASS seven light shortcuts, capability gate, next effect and knob bindings after reload',flush=True)
            p.locator('.key').first.click()
            print('PASS legacy mouse gate, all 16 mouse actions, speed and horizontal wheel on key and knob after reload',flush=True)
            label.fill('Draft')
            Device.approved=False
            click('Save edits')
            connect()
            assert label.input_value()=='Draft'
            status['revision']+=1
            click('Save edits')
            p.locator('.banner').filter(has_text='Settings changed').wait_for()
            assert len(writes)==2
            click('Reload')
            p.locator('dialog').get_by_text('Discard').click()
            p.locator('.banner[role=alert]').wait_for(state='hidden')
            click('Lighting')
            assert p.locator('.mode').count()==12
            assert not p.get_by_text('Test on deck',exact=True).count()
            assert not p.get_by_text('Save lighting',exact=True).count()
            with p.expect_response(url+'api/led/preview'):
                click('Rainbow')
            assert previews[-1]['mode']==3
            p.get_by_label('Speed').fill('100')
            p.get_by_label('Saturation').fill('38')
            synced()
            assert previews[-1]==dict(mode=3,S=38,speed=1,brightness=68)
            assert writes[-1]==previews[-1]
            scan('lighting')
            modes=p.locator('.modes').bounding_box()
            anchor=position()
            click('Solid')
            assert p.locator('.modes').bounding_box()==modes and position()==anchor
            print('PASS effect grid position unchanged between Rainbow and Solid')
            p.get_by_label('Effect color').fill('#123456')
            synced()
            assert writes[-1]==dict(mode=4,color='#123456',brightness=68)
            Device.fail=True
            click('Choose #ff526b')
            p.get_by_text('Not saved',exact=True).wait_for()
            assert p.get_by_label('Effect color').input_value()=='#ff526b'
            Device.fail=False
            click('Retry')
            synced()
            assert writes[-1]['color']=='#ff526b'
            Device.hold.set()
            p.get_by_label('Brightness').fill('52')
            for _ in range(60):
                if Device.saving.is_set():break
                p.wait_for_timeout(50)
            assert Device.saving.is_set()
            p.get_by_label('Brightness').fill('33')
            synced()
            assert not Device.overlap and writes[-1]['brightness']==33
            assert p.get_by_label('Brightness').input_value()=='33'
            count=len(writes)
            with p.expect_response(url+'api/led/preview'):
                p.get_by_label('Brightness').fill('29')
            status['revision']+=1
            p.locator('.banner').filter(has_text='Settings changed').wait_for()
            assert not p.get_by_text('Retry',exact=True).count()
            assert len(writes)==count
            click('Reload')
            p.locator('dialog').get_by_text('Discard').click()
            p.locator('.banner[role=alert]').wait_for(state='hidden')
            p.get_by_label('Brightness').wait_for()
            assert p.get_by_label('Brightness').input_value()=='33'
            click('Rainbow')
            assert p.get_by_label('Saturation').input_value()=='38'
            p.get_by_label('Brightness').fill('27')
            click('Device')
            p.locator('.device-panel').wait_for()
            assert writes[-1]==dict(mode=3,S=38,speed=1,brightness=27)
            assert not p.locator('dialog[open]').count()
            print('PASS live modes, colors, save retry, revision conflict, delayed responses, navigation flush',flush=True)
            scan('device')
            assert not p.get_by_label('Password').count()
            p.get_by_label('Wake threshold').fill('8')
            p.get_by_text('Sensor noise',exact=False).wait_for()
            p.get_by_label('Sleep after').select_option(label='10 minutes')
            click('Save wake')
            p.get_by_text('Up to date').wait_for()
            assert writes[-1]==dict(enabled=True,threshold=8,timeout=600)
            with p.expect_download() as download:click('Download backup')
            assert download.value.path().read_bytes()==b'1234'
            click('Test controls')
            stop=p.get_by_role('button',name='Stop test')
            stop.wait_for()
            status.update(event=64+32,seen=0xFFFFFFFF)
            p.get_by_text('32 / 32',exact=True).wait_for()
            assert p.get_by_text('Wave Far',exact=True).count()==1
            stop.click()
            stop.wait_for(state='hidden')
            assert not status['testing']
            count=len(writes)
            picker=p.get_by_label('Backup file')
            def choose(data):
                picker.set_input_files(dict(name='test.ddp',mimeType='application/octet-stream',buffer=data))
            choose(b'0000')
            p.get_by_text('Invalid or damaged backup.',exact=False).wait_for()
            choose(b'1234')
            p.get_by_role('dialog',name='Restore backup').get_by_text('Cancel').click()
            assert len(writes)==count
            choose(b'1234')
            p.get_by_role('dialog').get_by_role('button',name='Restore backup').click()
            p.get_by_text('Profile updated').wait_for()
            assert writes[-1]==('profile',b'1234')
            for op,path in [('Reset mappings','layers/restore'),('Undo last save','undo')]:
                click(op)
                p.get_by_role('dialog').get_by_role('button',name=op).click()
                p.get_by_role('button',name='Test controls').wait_for()
                p.locator('.shell:not([inert])').wait_for()
                assert writes[-1][0]==path
            click('Keymap')
            p.get_by_role('button',name='Gesture sensor').click()
            click('Wave Up')
            click('Unassigned')
            click('Save edits')
            p.locator('.shell:not([inert])').wait_for()
            assert writes[-1]['gesture_map']==dict(gestures,up=0)
            print('PASS gesture edit, control test, backup preview, cancel, restore, reset, undo')
            click('Sign out')
            p.locator('.code input').wait_for()
            assert not errors,errors
            hotspot_test(browser)
            print('PASS 36 viewport checks, lighting, preview, wake settings, backup, pairing, brightness, layer selection, macros, UTF-8, knob, failed save, reload, expiry, conflict, logout')
        except Exception:
            print(errors,p.locator('body').inner_text()[:250],flush=True)
            shot('failure')
            raise
        finally:
            browser.close()
            for srv in (mock,bridge):srv.shutdown()
if __name__=='__main__':test()
