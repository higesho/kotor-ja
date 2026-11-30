# burned-in subtitle cards of a Bink movie: text pixels in the band below the picture, every frame
#   python movie_cards.py MOVIEDIR OUTDIR NAME Y0 Y1   -> OUTDIR/NAME.cards.json [{"f0","f1","t0","t1"}] + OUTDIR/NAME_cards.png (crops, numbered)
import os, sys, json, subprocess
import numpy as np
from PIL import Image, ImageDraw
mdir, odir, name, y0, y1 = sys.argv[1], sys.argv[2], sys.argv[3], int(sys.argv[4]), int(sys.argv[5])
f = os.path.join(mdir, name + '.bik')
w, h = map(int, subprocess.run(['ffprobe', '-v', 'error', '-select_streams', 'v', '-show_entries', 'stream=width,height', '-of', 'csv=p=0', f], capture_output=True, text=True).stdout.strip().split(','))
num, den = map(int, subprocess.run(['ffprobe', '-v', 'error', '-select_streams', 'v', '-show_entries', 'stream=r_frame_rate', '-of', 'csv=p=0', f], capture_output=True, text=True).stdout.strip().split('/'))
fps = num / den
bh = y1 - y0
raw = subprocess.run(['ffmpeg', '-v', 'error', '-i', f, '-an', '-vf', 'crop=%d:%d:0:%d,format=rgb24' % (w, bh, y0), '-f', 'rawvideo', '-'], capture_output=True).stdout
a = np.frombuffer(raw, np.uint8).reshape(-1, bh, w, 3)
mask = a.max(axis=3) > 70
cnt = mask.sum(axis=(1, 2))
cards = []; i = 0; n = len(a)
while i < n:
    if cnt[i] < 30: i += 1; continue
    j = i + 1
    while j < n and cnt[j] >= 30:
        inter = (mask[j] & mask[j - 1]).sum(); uni = (mask[j] | mask[j - 1]).sum()
        if inter / max(uni, 1) < 0.5: break
        j += 1
    if j - i >= 6: cards.append({'f0': i, 'f1': j, 't0': round(i / fps, 2), 't1': round(j / fps, 2)})
    i = j
json.dump({'fps': fps, 'w': w, 'h': h, 'y0': y0, 'y1': y1, 'frames': n, 'cards': cards}, open(os.path.join(odir, name + '.cards.json'), 'w'), indent=0)
# contact sheet of the band at each card's middle frame
sc = min(1.0, 1200 / w)
cw, ch = int(w * sc), int(bh * sc)
sheet = Image.new('RGB', (cw, (ch + 18) * max(1, len(cards))))
d = ImageDraw.Draw(sheet)
for k, c in enumerate(cards):
    im = Image.fromarray(a[(c['f0'] + c['f1']) // 2]).resize((cw, ch))
    sheet.paste(im, (0, k * (ch + 18) + 18)); d.text((4, k * (ch + 18) + 2), '#%d  %.2f-%.2f' % (k, c['t0'], c['t1']), fill=(255, 255, 0))
sheet.save(os.path.join(odir, name + '_cards.png'))
print(name, w, h, round(fps, 3), n, len(cards))
