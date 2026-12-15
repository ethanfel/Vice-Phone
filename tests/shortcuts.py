from playwright.sync_api import expect

def check_shortcuts(page):
    page.set_default_timeout(3800)
    page.locator('#layout summary').tap()
    assert page.locator('.slot input').evaluate_all('els=>els.map(e=>e.value)')==[
        'WhatUp','Contacts','Camera','Fitness','Gallery','Snapmatic','News','Weather','WAiNK','My settings']
    page.locator('#addApp').tap()
    assert page.locator('.slot').count()==11
    page.locator('.slot input').last.fill('Custom')
    page.locator('.slot input').last.blur()
    page.locator('footer button').tap()
    expect(page.locator('.shortcut').last).to_have_attribute('aria-label','Custom')
    page.evaluate('''() => {
        window.vpEvents=[];
        const s={time:"02:19",live:true,focus:true,phone:true,pos:[0,0],heading:0,speed:0,controls:true,ack:0,result:0};
        window.tock=()=>vpUpdate(JSON.stringify(s));tock();
        window.mock=s;
        window.poller=setInterval(tock,50);
        ViceAndroid.send=cmd=>{
            vpEvents.push(cmd);
            const id=s.ack+1;
            setTimeout(()=>{vpUpdate(JSON.stringify({request:id}));s.ack=id;s.result=s.reject?3:1;tock()},40);
        };
        for(let start=0;start<16;start++)for(let end=0;end<16;end++){
            let pos=start;
            for(let step=0;step<7;step++){
                const [cmd,inc]=nextMove(pos,end);
                if(cmd==='select')break;
                if(Math.abs(inc)===1&&Math.floor(pos/4)!==Math.floor((pos+inc)/4))throw Error('Wrapped');
                pos+=inc;
                if(pos<0||pos>Math.max(start,end,3))throw Error('Empty slot');
            }
            if(pos!==end)throw Error('Wrong target');
        }
    }''')
    page.locator('.shortcut').nth(6).tap()
    expect(page.locator('#currentApp')).to_have_text('News')
    expect(page.locator('.pad')).to_be_visible()
    assert page.locator('.pad button').count()==5
    assert not page.locator('#padToggle,#specialButtons').count()
    assert page.evaluate('vpEvents')==['right','right','down','select']
    expect(page.locator('#tabBar')).to_be_hidden()
    expect(page.locator('#menuActions')).to_be_hidden()
    page.evaluate('mock.menuControls=true;tock()')
    for width,height in [(320,620),(390,844),(412,915),(360,715)]:
        page.set_viewport_size({'width':width,'height':height})
        expect(page.locator('#menuActions')).to_be_visible()
        assert page.evaluate('document.documentElement.scrollWidth <= window.innerWidth')
        assert page.locator('#padActions').evaluate('el=>el.getBoundingClientRect().bottom<=innerHeight')
    for flag in ['focus','controls','live']:
        page.evaluate('k=>{mock[k]=false;tock()}',flag)
        for action in ['options','extra','tabLeft','tabRight']:
            assert page.locator('#buttons [data-cmd="'+action+'"]').is_disabled()
        page.evaluate('k=>{mock[k]=true;tock()}',flag)
    # A missing menu signal must leave any app's controls usable after Back.
    page.locator('#menuActions [data-cmd="extra"]').tap()
    page.wait_for_timeout(360)
    assert page.evaluate('vpEvents.pop()')=='extra'
    page.locator('footer button').tap()
    expect(page.locator('#alreadyHome')).to_have_text('Show apps here')
    expect(page.locator('#currentApp')).to_have_text('News')
    page.locator('#alreadyHome').tap()
    expect(page.locator('#home')).to_be_visible()
    assert page.evaluate('vpEvents')==['right','right','down','select','back']
    page.locator('#match').tap()
    expect(page.locator('#syncHint')).to_have_text('Tap the icon highlighted on your PC')
    page.locator('.shortcut').nth(8).tap()
    expect(page.locator('#appName')).to_have_text('WAiNK')
    assert page.evaluate('vpEvents.length')==5
    page.locator('.shortcut').nth(9).tap()
    expect(page.locator('#currentApp')).to_have_text('My settings')
    assert page.evaluate('vpEvents.slice(5)')==['right','select']
    page.evaluate('mock.reject=true')
    page.locator('footer button').tap()
    expect(page.locator('#toast')).to_have_text('Game declined input')
    expect(page.locator('#remote')).to_be_visible()
    page.evaluate('mock.reject=false')
    page.go_back()
    expect(page.locator('#alreadyHome')).to_have_text('Show apps here')
    expect(page.locator('#currentApp')).to_have_text('My settings')
    page.locator('#alreadyHome').tap()
    expect(page.locator('#home')).to_be_visible()
    assert page.evaluate('vpEvents.slice(7)')==['back','back']
    page.locator('#reminderBar').tap()
    expect(page.locator('#currentApp')).to_have_text('Reminders')
    page.locator('#alreadyHome').tap()
    expect(page.locator('#home')).to_be_visible()
    expect(page.locator('#match')).to_have_attribute('aria-pressed','true')
    page.locator('.shortcut').nth(8).tap()
    assert page.evaluate("vpEvents.slice(9)")==['reminders']
    page.wait_for_timeout(360)
    page.locator('.shortcut').nth(3).tap()
    page.wait_for_timeout(90)
    page.evaluate("mock.focus=false;tock()")
    page.wait_for_timeout(520)
    assert page.evaluate('vpEvents.slice(10)')==['up']
    # A physical Back on the PC must dismiss the app panel without another input.
    page.evaluate('mock.focus=true;mock.screenFeedback=true;mock.grid=true;tock()')
    page.locator('#match').tap()
    page.locator('.shortcut').nth(5).tap()
    page.locator('.shortcut').nth(5).tap()
    expect(page.locator('#currentApp')).to_have_text('Snapmatic')
    page.evaluate('mock.grid=false;tock()')
    expect(page.locator('#remote')).to_be_visible()
    page.evaluate('mock.grid=true;tock()')
    expect(page.locator('#home')).to_be_visible()
    assert page.evaluate('vpEvents.slice(11)')==['gridSelect']
    print('Grid restoration from the PC returned to the icons with no extra Back.')
    # Exact reported route. The host can accept commands with grid unknown,
    # including two levels of navigation inside Snapmatic.
    page.evaluate('mock.grid=null;tock()')
    page.locator('.shortcut').nth(5).tap()
    expect(page.locator('#currentApp')).to_have_text('Snapmatic')
    page.locator('#menuActions [data-cmd=options]').tap()
    page.wait_for_timeout(350)
    page.locator('#buttons [data-cmd=back]').tap()
    expect(page.locator('#alreadyHome')).to_have_text('Show apps here')
    expect(page.locator('#currentApp')).to_have_text('Snapmatic')
    expect(page.locator('#menuActions [data-cmd=options]')).to_be_enabled()
    page.locator('#padArea [data-cmd=select]').tap()
    page.wait_for_timeout(350)
    assert page.evaluate('vpBack()')
    expect(page.locator('#alreadyHome')).to_have_text('Show apps here')
    expect(page.locator('#remote')).to_be_visible()
    assert page.evaluate('vpBack()')
    page.wait_for_function('()=>returning===null')
    assert page.evaluate('vpEvents.slice(12)')==['gridSelect','options','back','select','back','back']
    page.evaluate('mock.grid=true;tock()')
    expect(page.locator('#home')).to_be_visible()
    assert page.evaluate('vpEvents.length')==18
    assert not page.evaluate('vpBack()')
    print('Unknown submenu depth kept controls until delayed grid confirmation.')
    page.evaluate('clearInterval(poller)')
    print('Saved layout migration, all grid paths, matching, return, rejection and focus loss passed.')
