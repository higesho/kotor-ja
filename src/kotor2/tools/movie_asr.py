# transcribe the speech in movies/*.bik (faster-whisper) -> work/movies/NAME.json [{start,end,text}] + work/movies/summary.txt
import os, sys, json, subprocess, glob
from faster_whisper import WhisperModel
ROOT = os.path.normpath(os.path.join(os.path.dirname(os.path.abspath(__file__)), '..'))
MOV = os.path.join(ROOT, '..', 'movies')
OUT = os.path.join(ROOT, 'work', 'movies')
model = WhisperModel(sys.argv[1] if len(sys.argv) > 1 else 'large-v3', device='auto', compute_type='auto', local_files_only=True)
summ = []
for f in sorted(glob.glob(os.path.join(MOV, '*.bik'))):
    n = os.path.basename(f)[:-4]
    wav = os.path.join(OUT, n + '.wav')
    if subprocess.run(['ffmpeg', '-v', 'error', '-y', '-i', f, '-vn', '-ac', '1', '-ar', '16000', wav]).returncode: continue
    segs, info = model.transcribe(wav, vad_filter=True, language='en')
    s = [{'start': round(x.start, 2), 'end': round(x.end, 2), 'text': x.text.strip(), 'nsp': round(x.no_speech_prob, 2)} for x in segs]
    json.dump(s, open(os.path.join(OUT, n + '.json'), 'w', encoding='utf-8'), ensure_ascii=False, indent=0)
    os.remove(wav)
    summ.append('%s %d %s' % (n, len(s), ' / '.join(x['text'] for x in s)[:200]))
    print(summ[-1], flush=True)
open(os.path.join(OUT, 'summary.txt'), 'w', encoding='utf-8').write('\n'.join(summ))
