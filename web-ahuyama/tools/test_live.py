"""Verify the packaged page against the physical login gate using only GET."""
import sys
import threading
from playwright.sync_api import sync_playwright
from preview import server

def check(address):
    with server((address,80)) as srv,sync_playwright() as pw:
        threading.Thread(target=srv.serve_forever,daemon=True).start()
        try:
            b=pw.chromium.launch(channel='chrome',headless=True)
            p=b.new_page(service_workers='block')
            url='http://127.0.0.1:'+str(srv.server_port)+'/'
            requests=[]
            def restrict(route):
                req=route.request
                assert req.method=='GET' and req.url in (url,url+'api/health')
                requests.append(req.url)
                route.continue_()
            p.route('**/*',restrict)
            with p.expect_response(url+'api/health') as future:
                p.goto(url)
            health=future.value.json()
            assert health['loginRequired'] and not health['unlocked']
            p.locator('.code input').wait_for(timeout=10000)
            print('PASS physical login gate',health['version'],len(requests),'GET requests. No pairing or writes.')
            b.close()
        finally:srv.shutdown()

if __name__=='__main__':check(sys.argv[1])
