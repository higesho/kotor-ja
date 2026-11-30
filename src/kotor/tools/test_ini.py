# test ini: copy of the user's original swkotor.ini (work/orig) with windowed 800x600.  "restore" puts the original back.
import os, sys, shutil
ROOT = os.path.normpath(os.path.join(os.path.dirname(os.path.abspath(__file__)), '..'))
ORIG = os.path.join(ROOT, 'work', 'orig', 'swkotor.ini')
GAME = os.path.join(ROOT, '..', 'swkotor.ini')
CRLF = '\r\n'
if len(sys.argv) > 1 and sys.argv[1] == 'restore':
    shutil.copy(ORIG, GAME); print('restored'); sys.exit()
t = open(ORIG, 'rb').read().decode('latin-1')
t = t.replace('FullScreen=1', CRLF.join(['FullScreen=0', 'Width=800', 'Height=600']))
t = t.rstrip(CRLF) + CRLF * 2 + CRLF.join(['[Display Options]', 'Width=800', 'Height=600', 'BitsPerPixel=32', 'RefreshRate=60']) + CRLF
open(GAME, 'wb').write(t.encode('latin-1'))
print('test ini')
