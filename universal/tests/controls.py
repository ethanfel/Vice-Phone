"""Use with the loopback ViceHook test host, PairPage=1, port 17892."""
import re, shutil
from playwright.sync_api import sync_playwright,expect
from pathlib import Path
out=Path('target/qa/mock')
pin=re.search(r'Code (\d{8})',(out/'VicePhone/Pair.html').read_text())[1]
with sync_playwright() as pw:
    browser=pw.chromium.launch(executable_path=shutil.which("google-chrome-stable"),headless=True)
    page=browser.new_page(viewport={'width':390,'height':844},is_mobile=True,has_touch=True)
    page.set_default_timeout(3900)
    page.on('pageerror',lambda e:print(str(e)))
    page.goto('http://127.0.0.1:17892/')
    page.locator('#code').fill(pin)
    page.locator('#saveBrowser').uncheck()
    page.locator('#pairNow').tap()
    expect(page.locator('#status')).to_have_text('Connected')
    assert not page.evaluate("localStorage.getItem('universal-key')")
    assert not (out/'VicePhone/Universal.key').exists()
    page.locator('.shortcut').nth(2).tap()
    expect(page.locator('#currentApp')).to_have_text('Camera',timeout=7500)
    page.wait_for_timeout(500)
    page.locator('#lensOpen').tap()
    page.screenshot(path='target/qa/camera.png')
    area=page.locator('#aim').bounding_box()
    x,y=area['x']+75,area['y']+54
    page.mouse.move(x,y)
    page.mouse.down()
    page.mouse.move(x+55,y+20)
    page.wait_for_timeout(200)
    page.mouse.up()
    page.locator('#zoomIn').click(delay=180)
    page.locator('#touchCamera [data-cmd=photo]').tap()
    page.wait_for_timeout(500)
    page.locator('#buttons [data-cmd="back"]').tap()
    expect(page.locator('#home')).to_be_visible()
    events=(out/'events.txt').read_text()
    assert all(v in events for v in ['PHOTO','PAN','ZOOM','BACK']) and 'ERROR:' not in events,events[-500:]
    assert not (out/'VicePhone/Pair.html').exists()
    print('Proton test host controls, session pairing and camera passed.')
    browser.close()
