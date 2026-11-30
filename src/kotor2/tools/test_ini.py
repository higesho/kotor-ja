# test ini: copy of the user's original swkotor2.ini (work/orig) with windowed 800x600.  "restore" puts the original back.
import os, sys, shutil, re
ROOT = os.path.normpath(os.path.join(os.path.dirname(os.path.abspath(__file__)), '..'))
ORIG = os.path.join(ROOT, 'work', 'orig', 'swkotor2.ini')
GAME = os.path.join(ROOT, '..', 'swkotor2.ini')
if len(sys.argv) > 1 and sys.argv[1] == 'restore':
    shutil.copy(ORIG, GAME); print('restored'); sys.exit()
t = open(ORIG, 'rb').read().decode('latin-1')
out, sec = [], ''
for line in t.split('\r\n') if '\r\n' in t else t.split('\n'):
    m = re.match(r'\[(.*)\]', line.strip())
    if m: sec = m.group(1)
    if sec in ('Display Options', 'Graphics Options'):
        if line.startswith('FullScreen='): line = 'FullScreen=0'
        elif line.startswith('Width='): line = 'Width=800'
        elif line.startswith('Height='): line = 'Height=600'
    out.append(line)
    if m and sec == 'Graphics Options': out.append('AllowWindowedMode=1')   # Aspyr build: windowed only with this
open(GAME, 'wb').write('\r\n'.join(out).encode('latin-1'))
print('test ini')
