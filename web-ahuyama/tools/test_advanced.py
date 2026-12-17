"""Packaged advanced-action editor against an isolated, revision-checked deck."""
import copy
from playwright.sync_api import sync_playwright
from test_editor import ROOT, layers, status, effects, wake, macros

def test():
    state=dict(status,unlocked=True,behaviors=True)
    deck=copy.deepcopy(layers)
    current=deck['aa0001']
    other=copy.deepcopy(current)
    rules={601:dict(id=601,name='Music',ms=150,taps=[[1,171],[2,168],[3,169]]),
           701:dict(id=701,name='Diagonal',ms=1500,path=[0,5,10,15],action=30)}
    origin='http://advanced.invalid/'
    writes=[]
    fail=[]
    errors=[]
    def route(r):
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
        assert path=='api/behaviors',path
        if req.method=='GET':
            return r.fulfill(json=dict(revision=state['revision'],timeout=1500,items=list(rules.values())))
        assert req.method=='POST' and req.headers.get('if-match')=='"'+str(state['revision'])+'"'
        if fail:return r.fulfill(status=fail.pop(),json={})
        data=req.post_data_json
        writes.append(copy.deepcopy(data))
        op=data.pop('op')
        id=data['id']
        if 'uuid' in data:
            assert data.pop('uuid')=='aa0001' and data.pop('pos')==0
            current['row0'][0].update(key_code=0 if op=='clear' else min(701,id),name='Test')
        if op=='delete':del rules[id]
        elif op!='clear':
            assert (id in rules)==(op=='update')
            rules[id]=data
        state['revision']+=1
        return r.fulfill(json=dict(saved=True))

    with sync_playwright() as pw:
        browser=pw.chromium.launch(channel='chrome',headless=True)
        p=browser.new_page(viewport=dict(width=1366,height=768),service_workers='block')
        p.route('**/*',route)
        p.on('pageerror',lambda e:errors.append(str(e)))
        p.on('dialog',lambda m:m.accept())
        p.set_default_timeout(6500)
        def button(name):return p.get_by_role('button',name=name,exact=True)
        def click(name):
            button(name).click()
            p.locator('.shell:not([inert])').wait_for()
        def label(name):return p.get_by_label(name,exact=True)
        def open_editor():
            click('Advanced actions')
            p.locator('dialog[open]').wait_for()
        def fits():
            assert p.evaluate('document.documentElement.scrollWidth<=innerWidth+1')
            assert p.locator('dialog[open]').evaluate('d=>d.scrollWidth<=d.clientWidth+1')
        try:
            p.goto(origin)
            click('Keymap')
            open_editor()
            assert label('Action name').input_value()=='Music'
            label('Saved action').select_option(label='+ New Tap Dance')
            label('Action name').fill('Tracks')
            label('Timing').fill('310')
            label('Tap count 2').fill('1')
            assert button('Save & assign').is_disabled()
            label('Tap count 2').fill('2')
            for width in (1366,390,320):
                p.set_viewport_size(dict(width=width,height=690))
                fits()
            fail.append(500)
            click('Save & assign')
            assert not writes and label('Timing').input_value()=='310'
            click('Save & assign')
            assert rules[602]==dict(id=602,name='Tracks',ms=310,taps=[[1,171],[2,168],[3,169]])
            assert current['row0'][0]['key_code']==602
            p.reload()
            click('Keymap')
            open_editor()
            assert button('Delete action').is_disabled()
            label('Tap action 1').select_option(label='Copy')
            click('Save action')
            assert rules[602]['taps'][0]==[1,500]
            open_editor()
            click('Mod-Tap')
            label('Action name').fill('EscControl')
            fits()
            click('Save & assign')
            assert rules[651]['tap']==41 and rules[651]['hold']==224
            open_editor()
            label('Tap action').select_option(label='Space')
            label('Hold action').select_option(label='Shift')
            click('Save action')
            assert rules[651]['tap']==44 and rules[651]['hold']==225
            open_editor()
            click('Unassign key')
            assert not current['row0'][0]['key_code']
            open_editor()
            click('Mod-Tap')
            click('Delete action')
            assert 651 not in rules
            open_editor()
            click('Leader Key')
            label('Saved action').select_option(label='+ New Leader Key')
            label('Action name').fill('Open')
            click('Position 01')
            click('Position 06')
            assert button('Save action').is_disabled()
            click('Undo step')
            click('Undo step')
            click('Position 02')
            click('Position 03')
            label('Sequence action').select_option(label='Paste')
            fits()
            click('Save & assign')
            assert rules[702]['path']==[1,2] and rules[702]['action']==501 and current['row0'][0]['key_code']==701
            current['row0'][0]=other['row0'][0]
            assert current==other and not errors,errors
            print('PASS advanced editor, atomic assignment, retry, reload, edit, remove, counts, prefix validation, 320–1366 px')
        except Exception:
            print(p.locator('body').inner_text()[-1000:],errors)
            raise
        finally:browser.close()

if __name__=='__main__':test()
