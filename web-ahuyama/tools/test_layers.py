"""Exercise the packaged Svelte layer controls against an isolated fake deck."""
import copy
import json
from playwright.sync_api import sync_playwright
from test_editor import ROOT, layers, status, effects, wake, macros

def test():
    device=copy.deepcopy(layers)
    device['aa0000']['gesture_map']=dict(device['aa0000']['gesture_map'],up=500)
    bank=copy.deepcopy(macros)
    state=dict(status,unlocked=True)
    origin='http://layers.invalid/'
    writes=[]
    fail=[]
    errors=[]
    def route(r):
        req=r.request
        if not req.url.startswith(origin):return r.abort()
        path=req.url[len(origin):]
        if path=='':return r.fulfill(path=ROOT/'dist/deepdeck.html',content_type='text/html')
        if path=='api/health':return r.fulfill(json=state)
        if path=='api/layers/layer_names':
            return r.fulfill(json=dict(data=[{'uuid':u} for u in device],limit=10,nameBytes=14,share=1))
        if path.startswith('api/layers?uuid='):return r.fulfill(json=device[path.split('=')[1]])
        if path=='api/macros':return r.fulfill(json={'macros':bank})
        if path=='api/led':return r.fulfill(json=dict(effects[8],effects=list(effects.values())))
        if path=='api/proximity':return r.fulfill(json=wake)
        assert req.method in ('POST','PUT') and path in ('api/layers','api/layers/manage'),(path,req.method)
        assert req.headers.get('if-match')=='"'+str(state['revision'])+'"'
        if fail:return r.fulfill(status=fail.pop(),json={})
        data=req.post_data_json
        writes.append(copy.deepcopy(data))
        uuid=data.pop('uuid')
        selected=list(device)[state['layer']]
        if path=='api/layers/manage':
            assert req.method=='POST'
            if data['op']=='switch':
                assert device[uuid]['active']
                state['layer']=list(device).index(uuid)
                return r.fulfill(json=state)
            removed=device.pop(uuid)
            if data['op']=='move':
                order=list(device.items())
                order.insert(data['to'],(uuid,removed))
                device.clear()
                device.update(order)
            else:assert data['op']=='delete'
        else:
            if req.method=='POST':
                assert not uuid and len(device)<10
                if 'share' in data:
                    assert data.pop('share')==1
                    chords={dep['id']:dep['key'] for dep in data.pop('dependencies')}
                    assert set(chords)==set(range(501,508))|{550}
                    assert all(chords[m['keycode']]==[k for k in m['key'] if k] for m in bank[:-1])
                uuid=f"{state['revision']:06x}"
            else:assert uuid in device
            device[uuid]=data
        enabled=[key for key in device if device[key]['active']]
        assert enabled
        state['layer']=list(device).index(selected if selected in enabled else enabled[0])
        state['layers']=len(device)
        state['revision']+=1
        return r.fulfill(json=dict(saved=True,uuid=uuid))

    with sync_playwright() as pw:
        browser=pw.chromium.launch(channel='chrome',headless=True)
        p=browser.new_page(viewport=dict(width=1366,height=768),service_workers='block')
        p.route('**/*',route)
        p.on('pageerror',lambda e:errors.append(str(e)))
        p.set_default_timeout(5000)
        def button(text):return p.get_by_role('button',name=text,exact=True)
        def click(text):
            button(text).click()
            ready()
        def ready():p.locator('.shell:not([inert])').wait_for()
        def row(name):return p.locator('.layers button').filter(has_text=name)
        def width():
            assert p.evaluate('document.documentElement.scrollWidth <= innerWidth+1')
        name=p.get_by_label('Layer name',exact=True)
        try:
            p.goto(origin)
            click('Manage layers')
            assert 'On deck' in row('Editing video').inner_text()
            row('Studio').click()
            assert state['layer']==1 and not writes
            click('Switch on deck')
            assert state['layer']==0 and state['revision']==2
            assert 'On deck' in row('Studio').inner_text()
            click('Duplicate')
            for invalid in ['   ','sTudio','é'*8]:
                name.fill(invalid)
                assert button('Create layer').is_disabled()
            name.fill('é'*7)
            assert button('Create layer').is_enabled()
            name.fill('Lab')
            fail.append(500)
            click('Create layer')
            assert len(device)==4 and name.input_value()=='Lab'
            click('Dismiss')
            click('Create layer')
            duplicate=list(device)[-1]
            assert duplicate!='aa0000' and device[duplicate]==dict(device['aa0000'],name='Lab')
            assert state['layer']==0
            button('Move layer up').press('Enter')
            ready()
            assert list(device)[-2]==duplicate
            row('Lab').drag_to(row('Studio'))
            ready()
            assert list(device)[0]==duplicate and state['layer']==1
            assert 'On deck' in row('Studio').inner_text()
            click('Done')
            click('Edit keymap')
            p.get_by_label('Key label').fill('Edit')
            state['layer']=2
            click('Save edits')
            assert device[duplicate]['row0'][0]['name']=='Edit'
            assert device['aa0000']['row0'][0]['name']=='Copy'
            assert p.get_by_text('On deck · Editing video',exact=True).is_visible()
            p.locator('nav').get_by_role('button',name='Home',exact=True).click()
            assert 'On deck' in row('Editing video').inner_text()
            click('Manage layers')
            click('Rename')
            name.fill('Lab 2')
            click('Save name')
            assert device[duplicate]['name']=='Lab 2'
            click('Disable')
            assert not button('Switch on deck').count()
            click('Enable')
            click('Delete')
            click('Cancel')
            assert duplicate in device
            click('Delete')
            click('Confirm delete')
            assert duplicate not in device and state['layer']==1
            print('PASS switch, copy, validation, retry, reorder, physical layer change, delete')
            # Export only the selected layer, including macros referenced by knobs and gestures.
            row('Studio').click()
            click('Export layer')
            with p.expect_download() as dl:click('Download layer')
            file=json.loads(dl.value.path().read_bytes())
            assert set(file)=={'format','version','layer','macros'}
            assert file['layer']==device['aa0000'] and 'uuid' not in file['layer']
            assert {m['id'] for m in file['macros']}==set(range(500,508))
            assert all(m['name']!='CustomMacro' for m in file['macros'])
            # A recipient uses a different macro slot for the same chord.
            bank[0]['keycode']=550
            for item in device.values():
                for i in range(4):
                    for key in item['row'+str(i)]:
                        if key['key_code']==500:key['key_code']=550
                for field in ['left_encoder_map','right_encoder_map','gesture_map']:
                    for control,code in item[field].items():
                        if code==500:item[field][control]=550
            state['revision']+=1
            p.reload()
            click('Manage layers')
            def upload(value):
                p.get_by_label('Layer file').set_input_files(dict(name='test.ddlayer',mimeType='application/json',
                    buffer=json.dumps(value).encode()))
                ready()
            before=copy.deepcopy(device)
            count=len(writes)
            upload(dict(file,version=2))
            p.locator('.banner').filter(has_text='version 1').wait_for()
            click('Dismiss')
            invalid=copy.deepcopy(file)
            invalid['layer']['row2'][2]['color']='blue'
            upload(invalid)
            p.locator('.banner').filter(has_text='Invalid layer').wait_for()
            click('Dismiss')
            blocked=copy.deepcopy(file)
            blocked['layer']['row2'][2]['key_code']=601
            blocked['macros'][0]['key']=[229,16]
            upload(blocked)
            p.get_by_text('Unsupported action 601',exact=False).wait_for()
            p.get_by_text('Create this macro first.',exact=False).wait_for()
            name.fill('Other')
            assert button('Add layer').is_disabled()
            click('Cancel')
            upload(file)
            assert button('Add layer').is_disabled()
            p.get_by_text('Review 32 controls').click()
            p.get_by_text('Gesture up · Copy').wait_for()
            p.get_by_text('Left knob Long press · Copy').wait_for()
            p.get_by_text('Copy (550)',exact=False).wait_for()
            p.set_viewport_size(dict(width=320,height=640))
            width()
            name.fill('Received')
            click('Cancel')
            assert len(writes)==count and before==device
            upload(file)
            name.fill('Received')
            fail.append(500)
            click('Add layer')
            assert before==device and name.input_value()=='Received'
            click('Dismiss')
            click('Add layer')
            imported=list(device)[-1]
            expected=copy.deepcopy(file['layer'])
            expected['name']='Received'
            expected['row0'][0]['key_code']=550
            for field in ['left_encoder_map','right_encoder_map']:
                expected[field]['long_press']=550
            expected['gesture_map']['up']=550
            assert device[imported]==expected
            for uuid,layer in before.items():assert device[uuid]==layer
            assert bank[0]['keycode']==550
            click('Delete')
            click('Confirm delete')
            assert before==device
            print('PASS single-layer transfer, controls, ID remap, dependency blockers, cancel and retry')
            p.set_viewport_size(dict(width=320,height=640))
            width()
            for layer in ('Editing video','Numpad'):
                row(layer).click()
                click('Disable')
            row('Studio').click()
            assert button('Disable').is_disabled() and button('Delete').is_disabled()
            assert state['layer']==0
            for n in range(6):
                click('New layer')
                width()
                name.fill('Layout '+str(n))
                click('Create layer')
            blank=list(device.values())[-1]
            for r in range(4):assert all(k['key_code']==0 for k in blank['row'+str(r)])
            for field in ['left_encoder_map','right_encoder_map','gesture_map']:
                assert all(v==0 for v in blank[field].values())
            assert len(device)==10
            assert button('New layer').is_disabled() and button('Duplicate').is_disabled()
            for w in (320,390,780,1366):
                p.set_viewport_size(dict(width=w,height=768))
                width()
                if w in (390,1366):p.screenshot(path=ROOT/'dist'/f'layers{w}.png',full_page=True)
            p.reload()
            click('Manage layers')
            assert p.locator('.layers button').count()==10
            assert 'On deck' in row('Studio').inner_text()
            row('Layout 5').click()
            count=len(writes)
            fail.append(409)
            click('Move layer up')
            p.locator('.banner').filter(has_text='Settings changed').wait_for()
            assert len(writes)==count
            assert not errors,errors
            print('PASS blank layers, last enabled protection, capacity, reload, conflict, mobile and desktop')
        except Exception:
            p.screenshot(path=ROOT/'dist/layer-failure.png',full_page=True)
            print('errors',errors,flush=True)
            raise
        finally:browser.close()

if __name__=='__main__':test()
