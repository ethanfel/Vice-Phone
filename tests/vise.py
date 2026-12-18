"""Simulate the Android JavaScript bridge. No game, pairing secrets or network required."""
import shutil
from pathlib import Path
from playwright.sync_api import sync_playwright, expect


def run():
    with sync_playwright() as pw:
        browser = pw.chromium.launch(executable_path=shutil.which("google-chrome-stable"))
        page = browser.new_page(viewport={"width": 360, "height": 720}, is_mobile=True, has_touch=True)
        page.set_default_timeout(2500)
        errors = []
        page.on("pageerror", lambda e: errors.append(str(e)))
        page.route("**/*", lambda route: route.fulfill(path=Path("web") / (route.request.url.split("/")[-1] or "index.html")))
        page.add_init_script("""window.sent=[];
            window.ViceAndroid={lock:()=>{},send:cmd=>sent.push(cmd),
              follow:(lock,apps)=>window.follow=[lock,apps]};
            window.data={live:true,pos:[0,0],controls:true,focus:true,phone:false,call:'idle',
              viseHome:false,gridAvailable:true,menuControls:true,ack:0,result:0};
            window.tick=(changes={})=>{Object.assign(data,changes);vpUpdate(JSON.stringify(data))};
            window.ack=()=>{vpUpdate(JSON.stringify({request:data.ack+1}));tick({ack:data.ack+1,result:1})};""")
        page.goto("http://phone.test/")
        def tick(**kw):
            page.evaluate("d=>tick(d)", kw)
        def ack():
            page.evaluate("ack()")
            page.wait_for_timeout(340)
        def sent():
            return page.evaluate("sent")
        tiles = [f'{i:016x}' for i in range(1, 11)]
        tick()
        assert page.evaluate("window.follow") == [True, True]
        page.locator('[data-page="settings"]').tap()
        page.locator('#followApps').tap()
        assert page.evaluate("window.follow") == [True, False]
        page.reload()
        tick()
        assert page.evaluate("window.follow") == [True, False]
        page.evaluate("navigate('home')")
        expect(page.locator("#apps")).to_be_visible()
        tick(opening=True)
        page.locator("#apps button").first.tap()
        assert sent() == []
        page.locator("#shortcutCancel").tap()
        tick(opening=False)
        tick(call="ringing")
        expect(page.locator("#callBanner")).to_be_visible()
        page.locator("#answerCall").tap()
        assert sent() == ["answer"]
        ack()
        tick(call="connected")
        expect(page.locator("#answerCall")).to_be_hidden()
        tick(call="idle")
        expect(page.locator("#callBanner")).to_be_hidden()
        page.locator("#apps button").nth(2).tap()
        assert sent()[-1] == "open"
        ack()
        tick(phone=True, grid=True, gridReady=True, viseHome=True, tiles=tiles,
             selected=1, enabledTiles=511, unreadTiles=1)
        page.wait_for_timeout(310)
        tick()
        assert sent()[-1] == "right"
        expect(page.locator("#match")).to_be_hidden()
        expect(page.locator(".unread")).to_have_attribute("aria-label", "WhatUp")
        expect(page.locator("#apps button").nth(9)).to_be_disabled()
        ack()
        tick()
        assert sent() == ["answer", "open", "right"]
        tick(selected=2)
        assert sent()[-1] == "gridSelect"
        ack()
        tick(grid=None, tiles=None, selected=None)
        expect(page.locator("#currentApp")).to_have_text("Camera")
        page.locator("footer button").tap()
        assert sent()[-1] == "back"
        ack()
        page.wait_for_timeout(720)
        tick()
        expect(page.locator("#currentApp")).to_be_visible()
        tick(grid=True, tiles=tiles, selected=2)
        expect(page.locator("#apps")).to_be_visible()
        page.locator("#apps button").nth(3).tap()
        assert sent()[-1] == "right"
        ack()
        tick()
        page.wait_for_timeout(1460)
        tick()
        assert sent().count("gridSelect") == 1 and sent().count("right") == 2
        expect(page.locator("#shortcutCancel")).to_be_hidden()
        # A tapped notification uses the native reader once. No game input
        # while following is disabled or while the PC cannot confirm the grid.
        page.evaluate("sent.length=0;vpMessageTap()")
        assert sent() == []
        page.evaluate("document.getElementById('followApps').click()")
        tick(phone=False,grid=None,tiles=None,selected=None,gridReady=False,opening=True)
        page.evaluate("ViceAndroid.inbox=()=>{throw Error('reader reopened')};vpMessageTap()")
        tick()
        assert sent() == []
        tick(phone=True,opening=False)
        tick()
        assert sent() == []
        tick(grid=True,tiles=tiles,selected=1,gridReady=True)
        page.wait_for_timeout(315)
        tick()
        assert sent() == ["left"]
        ack()
        tick(selected=0)
        assert sent() == ["left", "gridSelect"]
        ack()
        # A stale home sample used to kick the controls out after 900ms.
        page.wait_for_timeout(1120)
        tick()
        expect(page.locator("#currentApp")).to_be_visible()
        page.evaluate("""window.reflected=[]; ViceAndroid.readerPage=k=>reflected.push(k);
                      ViceAndroid.readerHome=()=>reflected.push('home')""")
        a,b,c="00000001","00000002","00000003"
        def inbox(key):
            return dict(page="list",key=key,rows=[a,b,c])
        tick(grid=False,tiles=None,selected=None,phoneDepth=2,chat=inbox(a))
        expect(page.locator("#currentApp")).to_have_text("WhatUp")
        page.evaluate("k=>vpThread(k)",c)
        assert sent()[-1]=="down:"+a
        ack()
        tick()
        assert len(sent())==3
        tick(chat=inbox(b))
        assert sent()[-1]=="down:"+b
        ack()
        tick(chat=inbox(c))
        assert sent()[-1]=="select:"+c
        ack()
        tick(chat=dict(page="thread",key=c))
        page.evaluate("vpThread('')")
        assert sent()[-1]=="back:"+c
        ack()
        page.wait_for_timeout(230)
        tick(chat=inbox(c))
        expect(page.locator("#currentApp")).to_be_visible()
        # PC opens and exits a thread. Mirroring must not inject more inputs.
        tick(chat=dict(page="thread",key=b))
        tick(chat=inbox(b))
        assert page.evaluate("reflected.slice(-2)")==[b,""]
        page.evaluate("k=>vpMessageTap(k)",a)
        assert sent()[-1]=="up:"+b
        ack()
        # A changed list selection may not be accepted as the requested row.
        tick(chat=inbox(c))
        tick()
        assert len(sent())==7
        page.evaluate("sent.splice(2)")
        page.evaluate("vpMessageTap()")
        tick()
        assert len(sent()) == 2
        tick(grid=True,tiles=tiles,selected=0,phoneDepth=1,chat=None)
        assert page.evaluate("reflected.at(-1)")=="home"
        page.wait_for_timeout(950)
        tick()
        expect(page.locator("#apps")).to_be_visible()
        tick(call="ringing")
        page.evaluate("vpMessageTap()")
        tick(call="idle",focus=False)
        page.evaluate("vpMessageTap()")
        tick(focus=True)
        assert len(sent()) == 2
        # Repeated Android Back during the same list exit must not close
        # the handset. The reader can uncover only the finished home page.
        page.evaluate('''window.destinations=[];
            ViceAndroid.readerHome=()=>destinations.push(document.getElementById("home").hidden?"remote":"home");
            ViceAndroid.inbox=()=>true;sent.length=0''')
        page.locator("#apps button").first.tap()
        assert sent()==["gridSelect"]
        ack()
        tick(phoneDepth=2,grid=False,tiles=None,selected=None,chat=inbox(a))
        page.evaluate("vpExitChat();vpExitChat()")
        assert sent()==["gridSelect","back"]
        ack()
        tick(chat=None,phoneDepth=2)
        assert page.evaluate("destinations")==[]
        tick(phoneDepth=1,grid=None)
        expect(page.locator("#apps")).to_be_visible()
        assert page.evaluate("destinations")==["home"]
        tick(phoneDepth=1,grid=True,tiles=tiles,selected=0)
        page.wait_for_timeout(300)
        page.locator("#apps button").first.tap()
        ack()
        tick(phoneDepth=2,grid=False,tiles=None,selected=None,chat=inbox(a))
        page.evaluate("vpExitChat()")
        ack()
        tick(chat=None,phoneDepth=2)
        page.wait_for_timeout(1200)
        tick()
        expect(page.locator("#apps")).to_be_visible()
        assert page.evaluate("destinations")==["home","home"]
        assert sent()==["gridSelect","back","gridSelect","back"]
        tick(phoneDepth=1,grid=True,tiles=tiles,selected=0)
        # Live layout with Camera and the first icon on row three unavailable.
        assert page.evaluate("""()=>{
          for(let start=0;start<10;start++)for(let end=0;end<10;end++){
            if(!(763&(1<<end))){
              if(gridMove(start,end,763,10))return false;
              continue;
            }
            let at=start;
            for(let n=0;n<10&&at!==end;n++){
              const [,step]=gridMove(at,end,763,10);
              const to=at+step;
              if(!(763&(1<<to))||Math.abs(at%4-to%4)>1)return false;
              at=to;
            }
            if(at!==end||gridMove(at,end,763,10)[0]!=='select')return false;
          }
          return gridMove(0,3,9,4)===null;
        }""")
        for start,path in [(0,[("right",1),("down",5),("right",6)]),(2,[("down",6)])]:
            page.evaluate("sent.length=0")
            tick(selected=start,enabledTiles=763,chat=None)
            page.wait_for_timeout(320)
            expect(page.locator("#apps button").nth(2)).to_be_disabled()
            page.locator("#apps button").nth(6).tap()
            for i,(command,pos) in enumerate(path):
                assert sent()==[x[0] for x in path[:i+1]],sent()
                ack()
                tick()
                assert len(sent())==i+1
                tick(selected=pos)
            assert sent()[-1]=="gridSelect",sent()
            ack()
            tick(phoneDepth=2,grid=False,tiles=None,selected=None)
            expect(page.locator("#currentApp")).to_be_visible()
            page.locator("footer button").tap()
            assert sent()[-1]=="back"
            ack()
            tick(phoneDepth=1,grid=True,tiles=tiles,selected=6)
            expect(page.locator("#apps")).to_be_visible()
        tick(selected=0,enabledTiles=511)
        # Generic controls after opening an app on the PC. Back out of
        # Options, wait inside Snapmatic, then leave the app with system Back.
        page.evaluate("sent.length=0;navigate('remote')")
        tick(phoneDepth=2,grid=False,tiles=None,selected=None)
        expect(page.locator("#currentApp")).to_have_text("Controls")
        page.wait_for_timeout(550)
        page.locator('#remote [data-cmd="back"]').tap()
        assert sent()==["back"]
        ack()
        page.wait_for_timeout(550)
        tick()
        expect(page.locator("#remote")).to_be_visible()
        assert page.evaluate("vpBack()")
        assert sent()==["back","back"]
        ack()
        page.wait_for_timeout(550)
        tick()
        tick(phoneDepth=1,grid=True,tiles=tiles,selected=5)
        expect(page.locator("#apps")).to_be_visible()
        assert sent()==["back","back"]
        # Stable labels must follow a reordered app. Newly unlocked IDs get no guessed name.
        tick(tiles=[tiles[2], tiles[1], "aaaabbbb00000001"], selected=0)
        expect(page.locator(".picked")).to_have_attribute("aria-label", "Camera")
        expect(page.locator("#apps button").nth(2)).to_have_attribute("aria-label", "App 3")
        page.locator('nav [data-page="settings"]').tap()
        page.locator("#layout summary").tap()
        page.locator(".slot select").last.select_option("ryde")
        assert page.locator(".slot").count() == 3
        assert page.evaluate("document.documentElement.scrollWidth <= innerWidth")
        page.locator("#syncGrid").uncheck()
        assert page.locator(".slot").count() == 10
        page.locator("#syncGrid").check()
        assert page.locator(".slot input").last.input_value() == "RydeMe"
        tick(call="ringing")
        tick(live=False)
        expect(page.locator("#callBanner")).to_be_hidden()
        # A fresh phone can first see a 12-tile character. The two unlocked
        # apps are inserted among the defaults, shifting the other shortcuts.
        expanded = [f'{i+100:08x}'+k for i,k in enumerate(
            "26aeb1e5 2aa4beb8 b4af4fad 4dba207f 507d7316 33ca3f19 82ee0db3 34b5a344 50f26d82 6d09e55d 037d2f90 5f4b6e6f".split())]
        standard = [k for i,k in enumerate(expanded) if i not in (1,4)]
        names = ["WhatUp","RydeMe","Contacts","Camera","BuckMe","Fitness","Gallery",
                 "Snapmatic","News","Weather","WAiNK","Settings"]
        def icons():
            return page.locator("#apps button").evaluate_all("bs=>bs.map(b=>b.title)")
        page.evaluate("localStorage.clear();history.replaceState(null,'','/')")
        page.reload()
        tick(phone=False)
        page.locator("#apps button").nth(6).tap()  # News before the grid arrives
        assert sent()==["open"]
        ack()
        tick(phone=True,phoneDepth=1,grid=True,gridReady=True,tiles=expanded,selected=1,
             enabledTiles=4095,unreadTiles=163)
        assert icons()==names and page.evaluate("route.goal")==8
        expect(page.locator(".picked")).to_have_attribute("aria-label","RydeMe")
        page.evaluate("stopLaunch()")
        tick(tiles=standard,selected=6,enabledTiles=1023)
        assert icons()==[name for i,name in enumerate(names) if i not in (1,4)]
        tick(tiles=expanded,selected=4,enabledTiles=4095)
        assert icons()==names
        expect(page.locator(".picked")).to_have_attribute("aria-label","BuckMe")
        # Simulate the positional defaults saved by an older installation.
        page.evaluate("""ks=>{
          const old=defaults();
          const saved=Object.fromEntries(ks.map((k,i)=>[k,old[i]||{type:'other',name:'App '+(i+1)}]));
          saved[ks[0]]={type:'chat',name:'Chats'};
          localStorage.setItem(liveStore,JSON.stringify(saved));
        }""",expanded)
        page.reload()
        tick(phone=True,phoneDepth=1,grid=True,tiles=expanded,selected=11,enabledTiles=4095)
        assert icons()==['Chats',*names[1:]]
        assert not errors, errors
        browser.close()
        print("Calls, live grid, missed input, return, badges and profile isolation passed.")


if __name__ == "__main__":
    run()
