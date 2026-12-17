"""Read-only checks against the flashed board using fresh browser contexts."""
import http.client
import sys
from pathlib import Path
from playwright.sync_api import sync_playwright

ROOT = Path(__file__).resolve().parents[1]

def check(host):
    connection = http.client.HTTPConnection(host, timeout=25)
    try:
        packed = (ROOT/'dist/deepdeck.html.gz').read_bytes()
        for path in ('/', '/index.html', '/ahuyama.html'):
            connection.request('GET', path)
            res = connection.getresponse()
            assert res.status == 200 and res.getheader('Content-Type').startswith('text/html')
            assert res.getheader('Content-Encoding') == 'gzip'
            assert res.read() == packed
        connection.request('GET','/api/networks')
        res=connection.getresponse()
        assert res.status==403
        res.read()
        connection.close()
        connection.request('GET', '/main.js')
        res = connection.getresponse()
        assert res.status == 404
        res.read()
        print('PASS exact embedded Svelte bytes, aliases and removal of old JS', flush=True)
    finally:
        connection.close()

    origin = 'http://' + host
    with sync_playwright() as pw:
        browser = pw.chromium.launch(channel='chrome', headless=True)
        for path, width in [('/',1366), ('/',390), ('/index.html',1366), ('/ahuyama.html',390)]:
            context = browser.new_context(viewport={'width':width,'height':844}, service_workers='block')
            p = context.new_page()
            errors = []
            p.on('pageerror', lambda err: errors.append(str(err)))
            def local(route):
                request = route.request
                if request.method != 'GET' or not request.url.startswith(origin+'/'):
                    errors.append('Unexpected request')
                    return route.abort()
                route.continue_()
            p.route('**/*', local)
            p.on('response',lambda r: errors.append(r.status) if r.status >= 400 else None)
            p.goto(origin+path, wait_until='domcontentloaded', timeout=45000)
            p.locator('.code input').wait_for(timeout=20000)
            assert not errors, errors
            assert p.evaluate('document.documentElement.scrollWidth <= innerWidth + 1')
            print('PASS',path,'Chrome sign-in at',width,'px',flush=True)
            context.close()
        browser.close()

if __name__=='__main__':
    check(sys.argv[1])
