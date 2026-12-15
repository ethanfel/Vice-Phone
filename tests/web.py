"""Loopback headless Chrome acceptance tests. Pass a test host QR as argv[1] for the Proton test."""
import sys, subprocess, re, os, shutil
from pathlib import Path
from playwright.sync_api import sync_playwright,expect
Path("target/qa").mkdir(parents=True,exist_ok=True)
proc=None
if len(sys.argv)>1:
    url=open(sys.argv[1]).read().strip()
    live=True
else:
    proc=subprocess.Popen(['target/debug/vice-phone','--preview'],stdout=subprocess.PIPE,text=True)
    url=proc.stdout.readline().strip()
    live=False
assert re.fullmatch(r'http://127[.]0[.]0[.][12]:\d+/#\w{32}',url)
def run():
    with sync_playwright() as pw:
        browser=pw.chromium.launch(executable_path=shutil.which("google-chrome-stable"),headless=True)
        page=browser.new_page(viewport={"width":390,"height":844},is_mobile=True,has_touch=True)
        errors=[]
        page.on("pageerror",lambda e: errors.append(str(e)))
        page.on("console",lambda e:errors.append(e.text) if e.type=="error" else None)
        page.set_default_timeout(4500)
        page.goto(url)
        expect(page.locator('#status')).to_have_text('Connected' if live else 'Preview')
        assert page.locator('#clock').inner_text()=='6:42 pm'
        assert '#' not in page.url
        assert '1.5 km' in page.locator('#distance').inner_text()
        assert page.locator('#velocity').inner_text()=='67'
        for width,height in [(390,844),(320,620),(412,915),(768,1024)]:
            page.set_viewport_size({"width":width,"height":height})
            for name in ['home','navigate','remote','drive','settings']:
                if name!='home':page.locator('nav [data-page="'+name+'"]').tap()
                page.wait_for_selector('#'+name+' button:visible, #'+name+' canvas:visible')
                assert page.evaluate('document.documentElement.scrollWidth <= window.innerWidth'),(name,width)
                if width==390 or (name=='home' and width==320):
                    page.screenshot(path='target/qa/'+name+str(width)+'.png')
                if name!='home':
                    page.locator('footer button').tap()
                    page.wait_for_selector('#home button')
        page.locator('nav [data-page="settings"]').tap()
        page.locator('#imperial').tap()
        assert 'mph' in page.locator('.unit').first.inner_text()
        page.locator('footer button').tap()
        page.wait_for_selector('#home button')
        page.locator('nav [data-page="remote"]').tap()
        expect(page.locator('#promptHelp')).to_have_text("For an in-game notification")
        if live:
            Path(sys.argv[1]).with_name('ring').touch()
            expect(page.locator('#phoneState')).to_have_text('Phone open')
            for cmd,label in [('answer','Answer'),('accept','Accept alert'),('decline','Decline')]:
                page.locator('#prompts [data-cmd="'+cmd+'"]').tap()
                expect(page.locator('#toast')).to_have_text(label+' input sent. Check the game for the result.')
                page.wait_for_timeout(350)
            assert page.locator('#padArea [data-cmd="select"]').is_disabled()
            page.locator('footer button').tap()
            page.set_viewport_size({"width":390,"height":844})
            page.locator('.shortcut').nth(2).tap()
            expect(page.locator('#currentApp')).to_have_text('Camera',timeout=6500)
            page.wait_for_timeout(350)
            page.screenshot(path='target/qa/camera390.png')
            page.locator('.shutter').tap()
            page.wait_for_timeout(350)
            expect(page.locator('#padArea')).to_be_visible()
            assert not page.locator('#padToggle,#specialButtons').count()
            page.locator('#padArea [data-cmd="up"]').tap()
            page.wait_for_timeout(350)
            page.locator('#buttons [data-cmd="back"]').tap()
            expect(page.locator('#home')).to_be_visible()
            # New app immediately after Back, then Android-style Back, then R at the same slot.
            page.locator('.shortcut').nth(5).tap()
            expect(page.locator('#currentApp')).to_have_text('Snapmatic')
            expect(page.locator('#tabBar')).to_be_visible()
            page.screenshot(path='target/qa/snapmatic390.png')
            def tap_menu(action):
                button=page.locator('#buttons [data-cmd="'+action+'"]')
                page.wait_for_timeout(400)
                button.tap()
                page.wait_for_function('()=>state.grid===false && request==null && !returning')
                expect(page.locator('#currentApp')).to_have_text('Snapmatic')
                expect(page.locator('#remote')).to_be_visible()
            tap_menu('tabRight')
            tap_menu('tabLeft')
            tap_menu('options')
            tap_menu('extra')
            tap_menu('down')
            tap_menu('select')
            tap_menu('back')
            page.wait_for_timeout(350)
            page.go_back()
            page.wait_for_function('()=>state.grid===false && !returning && request==null')
            expect(page.locator('#remote')).to_be_visible()
            # Y did nothing. One more Back must restore both grids.
            page.wait_for_timeout(350)
            page.go_back()
            expect(page.locator('#home')).to_be_visible()
            expect(page.locator('#home')).to_be_visible()
            page.locator('#reminderBar').tap()
            expect(page.locator('#currentApp')).to_have_text('Reminders',timeout=6500)
            expect(page.locator('#padArea')).to_be_visible()
            assert page.locator('.pad button').count()==5
            expect(page.locator('#padPhoto')).to_be_hidden()
            page.screenshot(path='target/qa/reminders390.png')
            page.locator('footer button').tap()
            expect(page.locator('#home')).to_be_visible()
            expect(page.locator('#appName')).to_have_text('Snapmatic')
            page.locator('.shortcut').nth(8).tap()
            expect(page.locator('#currentApp')).to_have_text('WAiNK')
            page.locator('footer button').tap()
            expect(page.locator('#home')).to_be_visible()
            page.wait_for_timeout(500)
            page.locator('#home [data-cmd=back]').tap()
            expect(page.locator('#phoneState')).to_have_text('Phone closed')
            page.locator('#reminderBar').tap()
            expect(page.locator('#currentApp')).to_have_text('Reminders',timeout=6500)
            events=Path(sys.argv[1]).with_name('events.txt').read_text().splitlines()
            assert [v for v in events if v.startswith('APP ')]==['APP 2','APP 5','APP 8']
            assert events.count('CALL PICKED UP')==1 and 'RESPOND OPEN' not in events and 'ACCEPT' in events and 'DECLINE' in events
            assert 'MENU PROMPTS' in events and 'GRID WITHOUT PROMPTS' in events
            assert 'Vice Phone: TrueKeys menu timing available' in events
            assert events.count('REMINDERS')==2 and events.count('GRID')==4
            assert [v for v in events if v in ['TAB RIGHT','TAB LEFT','OPTIONS','EXTRA']]==['TAB RIGHT','TAB LEFT','OPTIONS','EXTRA']
            assert events.count('Vice Phone: grid restored')>=1
            assert not any('ERROR:' in v for v in events) and 'PHOTO' in events
            print('Native controls, per-app navigation, return to grid, and R passed.')
        else:
            assert page.locator('[data-cmd="open"]').is_disabled()
        assert page.request.get(url.split('/#')[0]+'/studio').status==404
        android=browser.new_page(viewport={"width":360,"height":715},is_mobile=True,has_touch=True)
        android.add_init_script("window.vpEvents=[];window.ViceAndroid={lock:()=>{},send:action=>vpEvents.push(action),test:()=>vpEvents.push('local-test'),stop:()=>{}}")
        android.on('pageerror',lambda e: errors.append(str(e)))
        android.add_init_script("""localStorage.setItem('vp-slots',JSON.stringify(
          ['chat','phone','camera','feed','photos','fitness','news','weather','reminders','settings'].map((type,i)=>(
          {type,name:['WhatUp','Phone','Camera','Feed','Photos','Fitness','News','Weather','Reminders','My settings'][i]}))))""")
        android.goto(url.split('#')[0])
        android.locator('nav [data-page="settings"]').tap()
        android.locator('#alert').tap()
        assert android.evaluate("window.vpEvents")==['local-test']
        from shortcuts import check_shortcuts
        check_shortcuts(android)
        android.close()
        other=browser.new_page()
        other.goto(url)
        other.wait_for_selector('#message')
        assert 'in use' in other.locator('#reason').inner_text()
        other.close()
        bad=browser.new_page()
        bad.goto(url.split('#')[0]+'#'+'0'*32)
        bad.wait_for_selector('#message')
        assert 'Pair your phone' in bad.locator('#reason').inner_text()
        bad.close()
        assert not errors,errors[:3]
        page.close()
        browser.close()
        print('Browser, controls, navigation, pairing and layout checks passed.')
try:run()
finally:
    if proc:
        proc.terminate();proc.wait()
