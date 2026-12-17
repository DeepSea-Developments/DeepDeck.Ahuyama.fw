"""Interactive test of the installed editor. Enter the physical Edit code in Chrome.
Only pairing and sign-out can modify the device. Lighting stays unchanged.
"""
import hashlib
import ipaddress
import sys
from playwright.sync_api import sync_playwright, TimeoutError as BrowserTimeout

def test(host):
    assert ipaddress.IPv4Address(host).is_private
    origin='http://'+host
    with sync_playwright() as pw:
        browser=pw.chromium.launch(channel='chrome',headless=False)
        context=browser.new_context(viewport={'width':1160,'height':780},service_workers='block')
        page=context.new_page()
        page.set_default_timeout(18000)
        errors=[]
        def restrict(route):
            req=route.request
            if req.url.startswith(origin+'/') and (req.method=='GET' or (
                req.method=='POST' and req.url in [origin+'/api/'+n for n in ['pair','lock']])):
                return route.continue_()
            errors.append('unexpected request blocked')
            route.abort()
        page.route('**/*',restrict)
        page.on('pageerror',lambda err:errors.append(type(err).__name__))
        def btn(label):return page.get_by_role('button',name=label,exact=True).first
        def nav(label):page.locator('nav').get_by_text(label,exact=True).click()
        def get(path):
            response=context.request.get(origin+'/api/'+path,timeout=15000)
            assert response.ok, (path,response.status)
            return response
        def profile():return hashlib.sha256(get('profile').body()).digest()
        try:
            page.goto(origin+'/',wait_until='domcontentloaded',timeout=45000)
            page.locator('.code input').wait_for()
            print('READY for manual Edit code entry in Chrome',flush=True)
            try:
                page.locator('.pcb').wait_for(timeout=150000)
            except BrowserTimeout:
                print('Manual sign-in pending or deck did not load',flush=True)
                return False
            print('PASS authenticated board visible',flush=True)
            health=get('health').json()
            assert health['unlocked'] and not health['errors'] and not health['recovery']
            assert health['wifiSetupMenu'] and not health['hotspot'] and health['ip']==host
            assert health.get('network') and health['channel'] and health['rssi']<0
            before=profile()
            assert page.locator('.layers button').count()==health['layers']
            assert page.locator('.pcb .key').count()==16 and page.locator('.pcb .knob').count()==2
            page.locator('.pcb .key').first.click()
            page.get_by_label('Key color').wait_for()
            btn('right knob').click()
            assert page.get_by_label('Knob action').locator('button').count()==5
            print('PASS real layers, 16 keys, key colors and knob inspector',flush=True)
            nav('Device')
            page.get_by_label('Sleep after').wait_for()
            assert page.get_by_label('Sleep after').locator('option').count()>=5
            networks=get('networks').json()
            assert health['wifiNetworks'] and networks['current']==health['network']
            assert networks['current'] in networks['saved']
            assert len(networks['saved'])<=networks['limit']==4
            assert all(isinstance(name,str) for name in networks['saved'])
            assert not {'pass','password'} & networks.keys()
            menu=page.locator('summary').filter(has_text='Manage networks')
            menu.click()
            password=page.get_by_label('Password',exact=True)
            assert password.is_visible() and password.input_value()==''
            assert btn('Connect to Wi-Fi').is_disabled()
            menu.click()
            print('PASS approved Wi-Fi management and empty credential form',flush=True)
            assert page.get_by_label('Wake threshold').is_visible()
            with page.expect_download() as backup:btn('Download backup').click()
            assert hashlib.sha256(backup.value.path().read_bytes()).digest()==before
            backup.value.delete()
            print('PASS Wi-Fi status, display timer, wake threshold and exact profile backup',flush=True)
            nav('Lighting')
            page.locator('.mode[aria-pressed=true]').wait_for()
            assert page.locator('.mode').count()>=12
            assert not btn('Test on deck').count()
            assert not btn('Save lighting').count()
            print('PASS live lighting controls present',flush=True)
            assert profile()==before
            assert get('health').json()['revision']==health['revision']
            assert not errors,errors
            print('PASS unchanged profile and revision',flush=True)
            return True
        finally:
            if not page.is_closed() and btn('Sign out').is_visible():
                btn('Sign out').click()
                page.locator('.code input').wait_for()
            browser.close()

if __name__=='__main__':
    if not test(sys.argv[1]):sys.exit(2)
