"""Offline integration tests for the packaged Svelte gesture controls."""
from playwright.sync_api import sync_playwright
from test_editor import ROOT, layers, status, effects, wake, macros

def test():
    options=dict(compound=False,feedback=True,sensitivity=1,window=800,cooldown=500)
    state=dict(status,unlocked=True,gestureOnline=True,gestures=options)
    origin='http://waves.invalid/'
    writes=[]
    fail=[]
    errors=[]
    def route(r):
        req=r.request
        if not req.url.startswith(origin):return r.abort()
        path=req.url[len(origin):]
        if path=='':return r.fulfill(path=ROOT/'dist/deepdeck.html',content_type='text/html')
        if path=='api/health':return r.fulfill(json=state)
        if path=='api/layers/layer_names':return r.fulfill(json=dict(data=[{'uuid':u} for u in layers]))
        if path.startswith('api/layers?uuid='):return r.fulfill(json=layers[path.split('=')[1]])
        if path=='api/macros':return r.fulfill(json={'macros':macros})
        if path=='api/led':return r.fulfill(json=dict(effects[8],effects=list(effects.values())))
        if path=='api/proximity':return r.fulfill(json=wake)
        if path=='api/test':
            state.update(testing=req.post_data_json['start'],testSeconds=60,waves=[])
            return r.fulfill(json=state)
        assert path=='api/gestures' and req.method=='POST'
        assert req.headers.get('if-match')=='"'+str(state['revision'])+'"'
        if fail:return r.fulfill(status=fail.pop(),json={})
        data=req.post_data_json
        writes.append(data)
        state.update(revision=state['revision']+1,gestures=data)
        return r.fulfill(json=state)

    with sync_playwright() as pw:
        browser=pw.chromium.launch(channel='chrome',headless=True)
        p=browser.new_page(viewport=dict(width=1366,height=768),service_workers='block')
        p.route('**/*',route)
        p.on('pageerror',lambda e:errors.append(str(e)))
        p.set_default_timeout(7000)
        def button(text):return p.get_by_role('button',name=text,exact=True)
        def click(text):
            button(text).click()
            p.locator('.shell:not([inert])').wait_for()
        def width():
            assert p.evaluate('document.documentElement.scrollWidth <= innerWidth+1')
        mode=p.get_by_label('Gesture mode')
        timer=p.get_by_label('Return window')
        try:
            p.goto(origin)
            click('Device')
            mode.select_option(label='Compound')
            assert timer.input_value()=='800'
            assert p.get_by_label('Wake threshold').is_disabled()
            timer.fill('1100')
            p.get_by_label('Gesture cooldown').fill('700')
            p.get_by_label('Sensitivity').select_option(label='Low')
            p.get_by_role('switch',name='Show return prompt on deck').click()
            for w in (1366,390,320):
                p.set_viewport_size(dict(width=w,height=740))
                width()
            fail.append(500)
            click('Save gestures')
            p.get_by_text('DeepDeck returned 500',exact=False).first.wait_for()
            click('Dismiss')
            assert not writes and timer.input_value()=='1100'
            click('Save gestures')
            assert writes==[dict(compound=True,feedback=False,sensitivity=0,window=1100,cooldown=700)]
            assert button('Save gestures').is_disabled()
            p.reload()
            click('Device')
            assert timer.input_value()=='1100'
            click('Test controls')
            state.update(waves=[130,234,110,410])
            p.get_by_text('Up · timed out').wait_for()
            rows=p.locator('dialog[open] div[aria-live] p').all_text_contents()
            assert rows==['Left · return Right','Left → Right · matched','Up · return Down','Up · timed out'],rows
            state.update(waves=[130,331,510,703])
            p.get_by_text('Left → Up · wrong return').wait_for()
            width()
            click('Stop test')
            assert not state['testing']
            click('Keymap')
            p.locator('summary').filter(has_text='Gestures').click()
            assert button('Wave Near').is_disabled() and button('Wave Far').is_disabled()
            assert 'Return Right' in button('Wave Left').inner_text()
            width()
            click('Device')
            mode.select_option(label='Simple')
            click('Discard gesture edits')
            assert timer.input_value()=='1100'
            state.update(gestureOnline=False)
            p.reload()
            click('Device')
            assert not mode.count()
            assert len(writes)==1 and not errors,errors
            print('PASS gestures, timing and feedback, retry, reconnect, ordered events, inactive mappings, offline, 320–1366 px')
        except Exception:
            print(p.locator('body').inner_text()[-950:],errors)
            raise
        finally:browser.close()

if __name__=='__main__':test()
