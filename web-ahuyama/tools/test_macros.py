"""Exercise macro editing and saved key/knob mappings through a simulated deck only."""
import copy
import base64
import json
import threading
from http.server import ThreadingHTTPServer
from playwright.sync_api import sync_playwright
from preview import ROOT,server
from test_editor import Device,macros,layers,status

class MacroDeck(Device):
    attempts=[]
    fault=None

    def do_GET(self):
        if self.path!='/api/macros' or not Device.approved:
            return super().do_GET()
        if self.command=='GET':
            # Deliberately small limits so hardcoded controls cannot pass.
            return self.reply(dict(macros=macros,limits=dict(slots=10,keys=3,nameBytes=7,minId=500,maxId=600,
                programBytes=512,steps=4,maxDelay=1500,totalDelay=2200)))
        data=json.loads(self.rfile.read(int(self.headers['Content-Length'])))
        MacroDeck.attempts.append((self.command,data))
        if self.headers.get('If-Match')!='"%d"'%status['revision']:return self.reply({},412)
        if MacroDeck.fault=='write':return self.reply({},500)
        if MacroDeck.fault=='conflict':
            status['revision']+=1
            return self.reply({},412)
        if self.command=='POST':
            if any(m['keycode']==data['keycode'] for m in macros):return self.reply({},400)
            macros.append(data)
            status['macros']=len(macros)
        else:
            item=next(m for m in macros if m['keycode']==data['keycode'])
            if data.get('remove'):
                macros.remove(item)
                status['macros']=len(macros)
            else:item.update(data)
        status['revision']+=1
        # Simulate an error after the write reached storage.
        if MacroDeck.fault=='response':return self.reply({},502)
        return self.reply({'saved':True})
    do_POST=do_PUT=do_GET

def test():
    status['programEvent']=0
    with ThreadingHTTPServer(('127.0.0.1',0),MacroDeck) as mock,server(mock.server_address) as bridge,sync_playwright() as pw:
        for srv in (mock,bridge):threading.Thread(target=srv.serve_forever,daemon=True).start()
        browser=pw.chromium.launch(channel='chrome',headless=True)
        p=browser.new_page(viewport={'width':1366,'height':768},service_workers='block')
        p.set_default_timeout(8500)
        errors=[]
        p.on('pageerror',lambda error:errors.append(str(error)))
        url='http://127.0.0.1:'+str(bridge.server_port)+'/'
        p.route('**/*',lambda r:r.continue_() if r.request.url.startswith(url) else r.abort())
        def button(s):return p.get_by_role('button',name=s,exact=True)
        def click(s):button(s).click()
        def saved():p.get_by_text('Up to date',exact=True).wait_for()
        def open_slot(text):p.locator('.library button').filter(has_text=text).click()
        def shot(name):p.screenshot(path=ROOT/'dist'/(name+'.png'),full_page=True)
        attempts=MacroDeck.attempts
        try:
            p.goto(url)
            p.locator('.code input').fill('123456')
            click('Connect')
            click('Macros')
            name=p.get_by_label('Macro name')
            assert name.input_value()=='Copy'
            assert 'M01' in p.locator('.library button[aria-pressed=true]').inner_text()
            assert p.locator('.number').first.inner_text()=='01'
            for w in [320,375,390,779,780,820,1024,1051,1366]:
                p.set_viewport_size({'width':w,'height':785})
                assert p.evaluate('document.documentElement.scrollWidth<=innerWidth+1'),w
                if w in (390,1366):shot('macros'+str(w))
            # Existing saved macro with a legacy trailing zero.
            before=copy.deepcopy(layers)
            p.set_viewport_size({'width':320,'height':640})
            for term,target in [('cmd','Super'),('right option','Right Alt'),('Windows','Super')]:
                p.get_by_label('Search macro keys').fill(term)
                assert button('Add '+target).is_visible()
            p.get_by_label('Search macro keys').fill('')
            click('Move Ctrl down')
            click('Remove C')
            click('Add Shift')
            click('Add A')
            assert button('Add B').is_disabled()
            click('Move A up')
            click('Remove Ctrl')
            name.fill('éééé')
            p.locator('.macros [role=alert]').filter(has_text='Use up to 7 UTF-8 bytes.').wait_for()
            assert button('Save macro').is_disabled()
            name.fill('  ')
            assert button('Save macro').is_disabled()
            name.fill('éééA')
            assert button('Save macro').is_enabled()
            open_slot('Paste')
            p.locator('dialog').get_by_role('button',name='Cancel').click()
            assert name.input_value()=='éééA'
            MacroDeck.fault='write'
            click('Save macro')
            p.locator('.macros [role=alert]').filter(has_text='500').wait_for()
            assert macros[0]['key']==[224,6,0] and name.input_value()=='éééA'
            MacroDeck.fault=None
            click('Retry')
            saved()
            p.set_viewport_size({'width':1366,'height':768})
            assert attempts==[('PUT',dict(name='éééA',keycode=500,key=[4,225]))]*2
            assert layers==before
            click('Keymap')
            p.locator('.key').first.click()
            assert 'A + Shift' in p.locator('.current').inner_text()
            click('right knob')
            p.locator("button[data-motion=long_press]").click()
            assert 'A + Shift' in p.locator('.current').inner_text()
            print('PASS first-key reorder and removal, real byte and chord limits, retry, unchanged matrix and knob assignments')
            click('Macros')
            click('Remove A')
            click('Remove Shift')
            # Double activation during a save must not issue another PUT.
            button('Save macro').evaluate('el=>{el.click();el.click()}')
            saved()
            assert attempts[2:]==[('PUT',dict(name='éééA',keycode=500,key=[]))]
            p.reload()
            click('Macros')
            assert name.input_value()=='éééA' and not p.locator('.chord button').count()
            click('New macro')
            assert name.input_value()==''
            name.fill('Select')
            click('Add Ctrl')
            click('Add A')
            MacroDeck.fault='response'
            click('Save macro')
            saved()
            assert attempts[3:]==[('POST',dict(name='Select',keycode=509,key=[224,4]))]
            assert button('New macro').is_disabled()
            MacroDeck.fault=None
            click('Keymap')
            p.locator('.key').first.click()
            p.get_by_label('Search actions').fill('Ctrl + A')
            click('Select')
            click('left knob')
            p.locator("button[data-motion=cw]").click()
            click('Select')
            click('Save edits')
            saved()
            active=layers['aa0001']
            assert active['row0'][0]['key_code']==active['left_encoder_map']['cw']==509
            print('PASS empty save, reload, unique create, lost response, capacity limit and new key/knob mappings')
            click('Macros')
            open_slot('Select')
            assert button('Delete macro').is_disabled()
            click('Pause')
            pause=p.get_by_label('Pause in milliseconds')
            pause.fill('1600')
            assert button('Save macro').is_disabled()
            pause.fill('550')
            click('Text')
            text=p.get_by_label('Text to type')
            text.fill('ñ')
            assert button('Save macro').is_disabled()
            text.fill('Z'*520)
            assert button('Save macro').is_disabled()
            paragraph='Hello, little world!\n'+'Mississippi. '*20
            text.fill(paragraph)
            click('Duplicate step 3')
            assert button('Save macro').is_disabled() and button('Pause').is_disabled()
            click('Remove step 4')
            click('Move step 3 up')
            click('Move step 2 down')
            assert text.input_value()==paragraph
            click('Preview')
            p.locator('.timeline .playing').first.wait_for()
            click('Stop preview')
            assert len(attempts)==4
            for w in (320,390,780,1366):
                p.set_viewport_size({'width':w,'height':760})
                assert p.evaluate('document.documentElement.scrollWidth<=innerWidth+1'),w
                if w in (390,1366):shot('sequence'+str(w))
            click('Save macro')
            saved()
            script=b'\x03\x02\x00\xe0\x04\x02\x26\x02\x01'+len(paragraph).to_bytes(2,'little')+paragraph.encode()
            assert base64.b64decode(macros[-1]['program'])==script and macros[-1]['key']==[]
            p.reload()
            click('Macros')
            open_slot('Select')
            click('Edit step 3')
            assert text.input_value()==paragraph
            click('Test with deck')
            p.get_by_text('Waiting for deck',exact=True).wait_for()
            for n,label in [(1,'Running'),(3,'Cancelled'),(2,'Completed')]:
                status['programEvent']=4096+509*4+n
                p.get_by_text(label,exact=True).wait_for()
            click('Stop monitoring')
            assert len(attempts)==5
            click('Remove step 3')
            click('Remove step 2')
            click('Use as held chord')
            click('Save macro')
            saved()
            assert macros[-1]['key']==[224,4] and not macros[-1]['program']
            open_slot('CustomMacro')
            click('Delete macro')
            click('Confirm delete')
            button('New macro').wait_for()
            p.locator('.library button').filter(has_text='CustomMacro').wait_for(state='detached')
            assert len(macros)==9 and macros[-1]['keycode']==509
            print('PASS variable text, mixed steps, timing, duplicates, ordering, preview, reload, conversion and deletion')
            name.fill('Another')
            MacroDeck.fault='conflict'
            click('Save macro')
            p.locator('.banner').filter(has_text='Settings changed').wait_for()
            assert name.input_value()=='Another' and button('Save macro').is_disabled()
            assert macros[-1]['name']=='Select'
            assert not errors,errors
            print('PASS concurrent revision rejected without dropping work, nine viewport checks')
        except Exception:
            print(errors,p.locator('body').inner_text()[:350],flush=True)
            shot('macro-failure')
            raise
        finally:
            browser.close()
            for srv in (mock,bridge):srv.shutdown()

if __name__=='__main__':test()
