# PC lines (who == "PC") that use gendered or rough speech; style.md says PC = 私, neutral speech.
#   python tools/scan_pc.py            -> counts + examples
#   python tools/scan_pc.py --list F   -> write the hits as JSON [{id,en,ja,chunk}] to F
import json, glob, os, re, sys, collections
ROOT = os.path.normpath(os.path.join(os.path.dirname(os.path.abspath(__file__)), '..'))
PAT = re.compile(r'俺|お前|僕|あたし|わし|だぜ|(?<!な)ぜ[。！？]|わよ|かしら|のよ[。！？]|てめえ|貴様|てやる|ぞ[。！？]')

def hits():
    out = []
    for f in sorted(glob.glob(os.path.join(ROOT, 'text', 'chunks', 'dlg_*.json'))):
        n = os.path.basename(f)[:-5]
        jf = os.path.join(ROOT, 'text', 'ja', n + '.json')
        if not os.path.exists(jf): continue
        ja = {u['id']: u['ja'] for u in json.load(open(jf, encoding='utf-8'))}
        for u in json.load(open(f, encoding='utf-8')):
            if u.get('who') == 'PC':
                j = ja.get(u['id'], '')
                if PAT.search(j): out.append({'id': u['id'], 'en': u['en'], 'ja': j, 'chunk': n})
    return out

if __name__ == '__main__':
    h = hits()
    if len(sys.argv) > 2 and sys.argv[1] == '--list':
        json.dump(h, open(sys.argv[2], 'w', encoding='utf-8'), ensure_ascii=False, indent=0)
    c = collections.Counter(m for x in h for m in set(PAT.findall(x['ja'])))
    print(len(h), c.most_common())
    for x in h[:10]: print(x['id'], x['en'][:50], '|', x['ja'][:50])
