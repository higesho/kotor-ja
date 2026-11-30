# term dictionary for translator hints: glossary.md tables + translated names (wave 1)
import os, re, json, glob
ROOT = os.path.normpath(os.path.join(os.path.dirname(os.path.abspath(__file__)), '..'))

def glossary():
    d = {}
    for line in open(os.path.join(ROOT, 'text', 'glossary.md'), encoding='utf-8'):
        if not line.startswith('|') or line.startswith('|---') or line.startswith('| 英語'): continue
        cols = [c.strip() for c in line.strip().strip('|').split('|')]
        if len(cols) < 2: continue
        en, ja = cols[0], cols[1]
        ens = [e.strip() for e in re.split(r'\s/\s', en)]
        jas = [j.strip() for j in re.split(r'\s/\s', ja)]
        if len(ens) == len(jas):
            for e, j in zip(ens, jas):
                e = re.sub(r'\s*\(.*?\)\s*', ' ', e).strip()
                if e and not e.startswith('['): d[e] = j
        else:
            for e in ens:
                e = re.sub(r'\s*\(.*?\)\s*', ' ', e).strip()
                if e and not e.startswith('['): d[e] = ja
    return d

_low = None
def lowfreq():
    global _low
    if _low is None:
        import aurora, collections
        _low = collections.Counter()
        for x in aurora.read_tlk()[1]:
            for w in re.findall(r"[a-z][a-z']+", x['text']): _low[w] += 1
    return _low

def names():
    d = {}
    lf = lowfreq()
    for f in sorted(glob.glob(os.path.join(ROOT, 'text', 'chunks', 'names_*.json'))):
        jf = f.replace(os.sep + 'chunks' + os.sep, os.sep + 'ja' + os.sep)
        if not os.path.exists(jf): continue
        ja = {u['id']: u['ja'] for u in json.load(open(jf, encoding='utf-8'))}
        for u in json.load(open(f, encoding='utf-8')):
            en = u['en'].strip(); j = ja.get(u['id'], '').strip()
            if not j or j == en: continue
            if u['kind'] not in ('creature', 'area', 'journal title', 'item', 'door', 'store', 'feat', 'force power / item ability', 'class', 'skill'): continue
            if not re.match(r"[A-Z]", en) or len(en) > 40 or re.search(r'\d', en): continue
            if u['kind'] in ('item', 'door', 'store', 'feat', 'force power / item ability', 'skill', 'class') and len(en.split()) < 2: continue
            if ' ' not in en and lf[en.lower()] > 3: continue      # common English word (May, Order, Ice...)
            d.setdefault(en, j)
    return d

def all_terms():
    d = names()
    d.update(glossary())     # glossary wins
    return d

_rx = None
# English words that are also ordinary words (or KOTOR 1 names that clash with them): never hinted
AMBIG = {'Mission', 'mine', 'Will', 'May', 'Order', 'party', 'level', 'skill', 'equip', 'feat', 'Attack', 'Damage', 'Defense',
         'Master', 'Scout', 'Soldier', 'container', 'Zax', 'Shen', 'Sunry', 'The One', 'Helena'}
def find(text, d):
    """terms of d that occur in text (longest first, whole words)"""
    out = {}
    for en in sorted(d, key=len, reverse=True):
        if len(en) < 3 or en in AMBIG: continue
        if en in text and re.search(r"(?<![A-Za-z])" + re.escape(en) + r"(?![a-z])", text):
            out[en] = d[en]
    return out

if __name__ == '__main__':
    d = all_terms(); print(len(d)); print(list(d.items())[:40])
