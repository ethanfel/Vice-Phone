"""Loopback only. Run after cargo build with Playwright and local Chrome."""
from pathlib import Path
import tempfile, os, shutil, subprocess
from playwright.sync_api import sync_playwright,expect
out=Path('target/qa')
out.mkdir(parents=True,exist_ok=True)
def start(folder):
    proc=subprocess.Popen(['target/debug/vice-phone','--preview'],stdout=subprocess.PIPE,text=True,env={**os.environ,'VP_PREVIEW_DIR':folder})
    url,code=proc.stdout.readline().strip().split()
    assert url=='http://127.0.0.1:17891/'
    return proc,url,code
def stop(proc):
    proc.terminate()
    proc.wait()
with tempfile.TemporaryDirectory() as folder, sync_playwright() as pw:
    browser=pw.chromium.launch(executable_path=shutil.which("google-chrome-stable"),headless=True)
    ctx=browser.new_context(viewport={'width':390,'height':844},is_mobile=True,has_touch=True)
    proc,url,code=start(folder)
    try:
        page=ctx.new_page()
        page.set_default_timeout(3700)
        errors=[]
        page.on("pageerror",lambda e: errors.append(str(e)))
        page.on("console",lambda e:errors.append(e.text) if e.type=="error" else None)
        page.goto(url)
        page.wait_for_selector('#code')
        page.screenshot(path=str(out/'pair.png'))
        assert code not in page.content()
        assert page.evaluate('fetch("/app.webmanifest").then(r=>r.json()).then(m=>m.start_url)')=='/'
        assert page.evaluate('fetch("/icon.png").then(r=>r.ok)')
        def pair(c):
            page.locator('#code').fill(c)
            page.locator('#pairNow').tap()
        pair('00000000')
        expect(page.locator('#detail')).to_contain_text('Incorrect')
        pair(code)
        expect(page.locator('#status')).to_have_text('Preview')
        assert page.url==url
        assert page.locator('#velocity').inner_text()=='67'
        assert '1.5 km' in page.locator('#distance').inner_text()
        assert page.evaluate("localStorage['universal-key'].length===64")
        for width,height in [(390,844),(320,620),(412,915),(768,1024)]:
            page.set_viewport_size({'width':width,'height':height})
            for name in ['home','navigate','remote','drive','settings']:
                if name!='home':page.locator('nav [data-page="'+name+'"]').tap()
                page.wait_for_selector('#'+name+' button:visible, #'+name+' canvas:visible')
                assert page.evaluate('document.documentElement.scrollWidth <= window.innerWidth'),(name,width)
                if width==390:page.screenshot(path=str(out/(name+'.png')))
                if name!='home':
                    page.locator('footer button').tap()
                    page.wait_for_selector('#home button')
        page.reload()
        expect(page.locator('#status')).to_have_text('Preview')
        page.evaluate("window.dispatchEvent(new Event('pagehide'))")
        page.wait_for_timeout(300)
        page.evaluate("window.dispatchEvent(new Event('pageshow'))")
        expect(page.locator('#status')).to_have_text('Preview')
        stop(proc)
        proc,_,new=start(folder)
        assert new=='0'
        page.reload()
        expect(page.locator('#status')).to_have_text('Preview')
        page.locator('nav [data-page="settings"]').tap()
        page.locator('#disconnect').tap()
        page.wait_for_selector('#code')
        assert not page.evaluate("localStorage.getItem('universal-key')")
        pair(code)
        expect(page.locator('#detail')).to_contain_text('forget the previous browser')
        assert not errors,errors[:4]
        print('Pair, eight-digit PIN, resume, revoke UX, layouts and telemetry passed')
    finally:
        stop(proc)
        browser.close()
