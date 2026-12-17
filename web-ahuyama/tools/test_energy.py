"""Exercise the production embedded editor through a loopback-only simulated deck."""
import json
import threading
from http.server import ThreadingHTTPServer
from playwright.sync_api import sync_playwright
from preview import ROOT,server
from test_editor import Device,status,effects,writes

settings=dict(highlight=False,color='#ffffff',fadeMs=400,dimSeconds=0,offSeconds=0,dimPercent=20)
previews=[]
commits=[]

class EnergyDeck(Device):
    fail_save=False
    def do_GET(self):
        if self.path!='/api/energy' or not Device.approved:
            return super().do_GET()
        if self.command=='GET':return self.reply(settings)
        data=json.loads(self.rfile.read(int(self.headers['Content-Length'])))
        if self.headers.get('If-Match')!='"%d"'%status['revision']:return self.reply({},412)
        if data.pop('preview',False):
            previews.append(data)
            return self.reply(data)
        if EnergyDeck.fail_save:return self.reply({},500)
        if settings!=data:
            commits.append(data)
            settings.update(data)
            status['revision']+=1
        return self.reply(settings)
    do_POST=do_PUT=do_GET

def test():
    with ThreadingHTTPServer(('127.0.0.1',0),EnergyDeck) as mock,server(mock.server_address) as bridge,sync_playwright() as pw:
        for srv in (mock,bridge):threading.Thread(target=srv.serve_forever,daemon=True).start()
        browser=pw.chromium.launch(channel='chrome',headless=True)
        p=browser.new_page(viewport={'width':1366,'height':768},service_workers='block')
        p.set_default_timeout(9500)
        errors=[]
        p.on('pageerror',lambda error:errors.append(str(error)))
        url='http://127.0.0.1:'+str(bridge.server_port)+'/'
        p.route('**/*',lambda r:r.continue_() if r.request.url.startswith(url) else r.abort())
        def click(s):p.get_by_role('button',name=s,exact=True).click()
        def control(s):return p.get_by_label(s,exact=True)
        def saved():p.locator('.sync-status').filter(has_text='Saved on deck').wait_for()
        def send(s,v):control(s).evaluate('(el,v)=>{el.value=v;el.dispatchEvent(new Event("input",{bubbles:true}))}',v)
        try:
            p.goto(url)
            p.locator('.code input').fill('123456')
            click('Connect')
            click('Lighting')
            assert not control('Press highlights').count()
            status.update(energySettings=True)
            p.reload()
            click('Lighting')
            control('Press highlights').check()
            send('Highlight color','#ef7733')
            send('Highlight fade','900')
            saved()
            assert previews and settings['highlight'] and settings['fadeMs']==900 and settings['color']=='#ef7733'
            n=len(commits)
            control('Dim after').select_option('30')
            control('Turn off after').select_option('120')
            assert control('Turn off after').locator('option[value="15"]').is_disabled()
            assert control('Dim after').locator('option[value="120"]').is_disabled()
            p.locator('input[aria-label="Dim to"]').evaluate('el=>{for(let i=11;i<=30;i++){el.value=i;el.dispatchEvent(new Event("input",{bubbles:true}))}}')
            saved()
            assert len(commits)==n+1 and settings['dimPercent']==30 and not writes
            for w in (320,375,390,779,780,940,1366):
                p.set_viewport_size({'width':w,'height':800})
                assert p.evaluate('document.documentElement.scrollWidth<=innerWidth+1'),w
                if w in (390,1366):p.screenshot(path=ROOT/'dist'/('energy'+str(w)+'.png'),full_page=True)
            p.reload()
            click('Lighting')
            assert control('Press highlights').is_checked() and control('Dim after').input_value()=='30'
            assert control('Highlight color').input_value()=='#ef7733'
            print('PASS legacy gate, color, fade, independent timers, preview, coalesced writes and reload')
            # Rapid changes on both surfaces must be written sequentially using fresh revisions.
            send('Brightness','54')
            send('Dim to','18')
            click('Home')
            p.locator('h1').filter(has_text='Lighting').wait_for(state='detached')
            assert settings['dimPercent']==18 and effects[Device.mode]['brightness']==54
            click('Lighting')
            EnergyDeck.fail_save=True
            control('Turn off after').select_option('0')
            p.locator('.sync-status').filter(has_text='Not saved').wait_for()
            assert settings['offSeconds']==120
            EnergyDeck.fail_save=False
            click('Retry')
            saved()
            assert not settings['offSeconds'] and settings['dimSeconds']==30
            status['revision']+=1
            control('Dim after').select_option('0')
            p.locator('.banner').filter(has_text='Settings changed').wait_for()
            assert settings['dimSeconds']==30 and not errors,errors
            print('PASS mixed lighting writes, navigation flush, retry and stale settings protection')
        except Exception:
            print(errors,p.locator('body').inner_text()[:550],flush=True)
            p.screenshot(path=ROOT/'dist'/'energy-failure.png',full_page=True)
            raise
        finally:
            browser.close()
            for srv in (mock,bridge):srv.shutdown()

if __name__=='__main__':test()
