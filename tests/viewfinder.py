from pathlib import Path
import tempfile,importlib.util,sys,time,struct,io
from PIL import Image
spec=importlib.util.spec_from_file_location('viewfinder',Path('tools/viewfinder.py'))
vf=importlib.util.module_from_spec(spec);spec.loader.exec_module(vf)
with tempfile.TemporaryDirectory() as d:
 p=Path(d); (p/'request').write_text('31 3')
 end=time.monotonic()+1
 vf.stream(p,31,lambda:time.monotonic()<end,True)
 for name,width in [('frame',1088),('photo',1280)]:
  data=(p/name).read_bytes()
  assert struct.unpack('>III',data[:12])[1]==31 and Image.open(io.BytesIO(data[12:])).width==width
  print(name,len(data))
 assert (p/'state').read_text()=='31 live'
