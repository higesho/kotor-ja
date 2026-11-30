# find English names rendered with more than one katakana spelling across chunks
#   python tools/name_scan.py  -> lines "Name: kata1 (n) / kata2 (n)"
import json, glob, os, re, collections
ROOT = os.path.normpath(os.path.join(os.path.dirname(os.path.abspath(__file__)), '..'))
src, ja = {}, {}
for f in glob.glob(os.path.join(ROOT, 'text', 'chunks', '*.json')):
    for u in json.load(open(f, encoding='utf-8')): src[u['id']] = u['en']
for f in glob.glob(os.path.join(ROOT, 'text', 'ja', '*.json')):
    for u in json.load(open(f, encoding='utf-8')): ja[u['id']] = u['ja']
KT = re.compile(r'[ァ-ヶー]{2,}')
tokc = collections.Counter()
lines_tok = {}
for i, j in ja.items():
    s = set(KT.findall(j)); lines_tok[i] = s; tokc.update(s)
words = collections.defaultdict(list)
for i, e in src.items():
    if i not in ja: continue
    for w in set(re.findall(r'\b[A-Z][a-z]{2,}(?:-[A-Z]?[a-z]+)?\b', e)): words[w].append(i)
STOP = set('The This That What There They Then When Where Which While With Your You Yes Just Well Will Have Here Some Very Even Also Only Once Like Perhaps Maybe Good Each From Into Such Much Many More Most Other Every About After Before Because Could Would Should Might Must Still Again Never Ever Always Nothing Something Anything Everything Thank Thanks Please Sorry Okay Look Wait Come Tell Take Give Find Make Know Think Want Need Let Don Can Didn Isn Wasn Aren Won Shouldn Couldn Wouldn'.split())
out = []
for w, ids in words.items():
    if len(ids) < 2 or w in STOP: continue
    c = collections.Counter()
    for i in ids: c.update(lines_tok[i])
    cands = [(t, n) for t, n in c.items() if n >= 1 and n / tokc[t] >= 0.5 and n / len(ids) >= 0.08]
    # drop candidates that are substrings of another candidate (full name vs given name)
    cands = [(t, n) for t, n in cands if not any(t != t2 and (t in t2 or t2 in t) and n2 >= n for t2, n2 in cands)]
    import difflib
    sim = [(a, b) for a in cands for b in cands if a[0] < b[0] and difflib.SequenceMatcher(None, a[0], b[0]).ratio() >= 0.5]
    if sim:
        keep = sorted({x for pr in sim for x in pr}, key=lambda x: -x[1])
        out.append((w, keep, len(ids)))
for w, cs, n in sorted(out, key=lambda x: -x[2]):
    print('%s (%d): %s' % (w, n, ' / '.join('%s %d' % t for t in cs)))
