# frames of a crawl movie every STEP seconds (bottom part), labelled: python crawl_strip.py BIK OUT.png STEP T0 T1
import sys, subprocess
from PIL import Image, ImageDraw
bik, out, step, t0, t1 = sys.argv[1], sys.argv[2], float(sys.argv[3]), float(sys.argv[4]), float(sys.argv[5])
ims = []; t = t0
while t <= t1:
    p = subprocess.run(['ffmpeg', '-v', 'error', '-ss', str(t), '-i', bik, '-frames:v', '1', '-vf', 'scale=480:-1', '-f', 'image2pipe', '-vcodec', 'png', '-'], capture_output=True).stdout
    import io; im = Image.open(io.BytesIO(p)).convert('RGB'); w, h = im.size
    im = im.crop((0, h // 2, w, h)); ImageDraw.Draw(im).text((4, 4), '%.1f' % t, fill=(255, 0, 0)); ims.append(im); t += step
w, h = ims[0].size; cols = 3
o = Image.new('RGB', (w * cols, h * ((len(ims) + cols - 1) // cols)))
for k, im in enumerate(ims): o.paste(im, ((k % cols) * w, (k // cols) * h))
o.save(out); print(o.size)
