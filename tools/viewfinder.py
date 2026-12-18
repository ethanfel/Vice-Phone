#!/usr/bin/python
"""One explicitly selected window, no screen or audio fallback. Private tmpfs IPC."""
import os,struct,sys,time,io,secrets,signal
from pathlib import Path

class End(Exception): pass
class Cancel(Exception): pass

def request(path):
    try:
        f=path/'request'
        if abs(time.time()-f.stat().st_mtime)>1.3:return 0,0
        with f.open('r') as stream:
            a,b=map(int,stream.read(48).split())
        if 0<a<=2147483647 and 0<=b<=2147483647:return a,b
    except (OSError,ValueError):pass
    return 0,0

def atomic(path,data):
    temp=path.with_suffix('.tmp')
    temp.write_bytes(data)
    temp.replace(path)

def state(path,token,value):
    atomic(path/'state',f'{token} {value}'.encode())

def jpeg(image,photo,token,serial):
    from PIL import Image
    image.thumbnail((5120,2880) if photo else (1088,720),Image.Resampling.BILINEAR)
    for quality in ([93,83,70,50] if photo else [78,62,47]):
        out=io.BytesIO()
        out.write(struct.pack('>III',0,token,serial))
        image.save(out,format='JPEG',quality=quality,subsampling=2)
        if out.tell()<=(4000000 if photo else 350000):return out.getvalue()
    raise ValueError('Image too large')

def portal(check,session):
    from gi.repository import Gio,GLib
    bus=Gio.bus_get_sync(Gio.BusType.SESSION,None)
    name='org.freedesktop.portal.Desktop'
    path='/org/freedesktop/portal/desktop'
    interface='org.freedesktop.portal.ScreenCast'
    def ask(method,sig,params,options):
        token='vp'+secrets.token_hex(9)
        options['handle_token']=GLib.Variant('s',token)
        expected=path+'/request/'+bus.get_unique_name()[1:].replace('.','_')+'/'+token
        result=[]
        handle=bus.signal_subscribe(name,'org.freedesktop.portal.Request','Response',expected,None,
            Gio.DBusSignalFlags.NONE,lambda *a:result.append(a[5].unpack()))
        try:
            bus.call_sync(name,path,interface,method,GLib.Variant(sig,(*params,options)),None,0,5000,None)
            until=time.monotonic()+70
            while not result:
                if time.monotonic()>until or not check():
                    bus.call_sync(name,expected,'org.freedesktop.portal.Request','Close',None,None,0,1500,None)
                    raise End()
                GLib.MainContext.default().iteration(False)
                time.sleep(.025)
            code,d=result[0]
            if code:raise Cancel()
            return d
        finally:bus.signal_unsubscribe(handle)
    sess=ask('CreateSession','(a{sv})',(),{'session_handle_token':GLib.Variant('s','vps'+secrets.token_hex(8))})['session_handle']
    session.append(lambda:bus.call_sync(name,sess,'org.freedesktop.portal.Session','Close',None,None,0,1500,None))
    ask('SelectSources','(oa{sv})',(sess,),{'types':GLib.Variant('u',2),'multiple':GLib.Variant('b',False)})
    streams=ask('Start','(osa{sv})',(sess,''),{})['streams']
    if len(streams)!=1 or streams[0][1].get('source_type',2)!=2:raise Cancel()
    result,fds=bus.call_with_unix_fd_list_sync(name,path,interface,'OpenPipeWireRemote',
        GLib.Variant('(oa{sv})',(sess,{})),None,0,5000,None,None)
    return fds.get(result.unpack()[0]),streams[0][0]

def stream(path,token,alive,fixture=False):
    import gi
    gi.require_version('Gst','1.0')
    from gi.repository import Gst
    from PIL import Image
    Gst.init(None)
    session=[]; pipe=None; fd=None
    def check():
        return alive() and request(path)[0]==token
    try:
        state(path,token,'choose')
        if fixture:source='videotestsrc is-live=true ! video/x-raw,width=1280,height=720'
        else:
            fd,node=portal(check,session)
            source=f'pipewiresrc fd={fd} path={node} do-timestamp=true'
        pipe=Gst.parse_launch(source+' ! queue max-size-buffers=1 leaky=downstream ! videorate drop-only=true max-rate=10 ! videoconvert n-threads=2 ! video/x-raw,format=RGB ! appsink name=out sync=false drop=true max-buffers=1')
        sink=pipe.get_by_name('out')
        pipe.set_state(Gst.State.PLAYING)
        seq=shot=0; last=time.monotonic()
        while check():
            sample=sink.emit('try-pull-sample',150*Gst.MSECOND)
            if not sample:
                if pipe.get_bus().pop_filtered(Gst.MessageType.ERROR|Gst.MessageType.EOS) or time.monotonic()-last>8:raise End()
                continue
            last=time.monotonic()
            caps=sample.get_caps().get_structure(0)
            w,h=caps.get_value('width'),caps.get_value('height')
            if w<=0 or h<=0 or w*h>34000000:raise End()
            buf=sample.get_buffer()
            ok,data=buf.map(Gst.MapFlags.READ)
            if not ok:raise End()
            try:im=Image.frombytes('RGB',(w,h),data.data,'raw','RGB',(w*3+3)&~3,1)
            finally:buf.unmap(data)
            current,take=request(path)
            if current!=token:raise End()
            if take and take!=shot:
                atomic(path/'photo',jpeg(im.copy(),True,token,take));shot=take
            seq+=1
            atomic(path/'frame',jpeg(im,False,token,seq))
            if seq==1:state(path,token,'live')
    finally:
        if pipe:pipe.set_state(Gst.State.NULL)
        if fd is not None:
            try:os.close(fd)
            except OSError:pass
        for close in session:
            try:close()
            except Exception:pass

def main():
    path=Path(sys.argv[1])
    parent=int(sys.argv[2])
    if not path.name.startswith('vice-view.') or path.is_symlink() or path.stat().st_uid!=os.getuid():return
    os.umask(0o077)
    def alive():return Path('/proc',str(parent)).exists()
    previous=0
    try:
        (path/'ready').touch()
        while alive():
            token,_=request(path)
            if token and token!=previous:
                previous=token
                try:stream(path,token,alive)
                except Cancel:state(path,token,'cancelled')
                except End:state(path,token,'ended')
                except Exception as e:
                    print('Vice Phone preview:',type(e).__name__,file=sys.stderr)
                    state(path,token,'failed')
                else:state(path,token,'ended')
                for file in ('frame','photo'):(path/file).unlink(missing_ok=True)
            time.sleep(.2)
    finally:
        for name in ('ready','state','request','frame','photo','frame.tmp','state.tmp','photo.tmp'):
            (path/name).unlink(missing_ok=True)
        path.rmdir()
if __name__=='__main__':main()
