# write text/pcfix/*.json (revised PC lines) back into text/ja/<chunk>.json
import json, glob, os
ROOT = os.path.normpath(os.path.join(os.path.dirname(os.path.abspath(__file__)), '..'))
where = {}
for f in glob.glob(os.path.join(ROOT, 'text', 'chunks', 'dlg_*.json')):
    n = os.path.basename(f)[:-5]
    for u in json.load(open(f, encoding='utf-8')): where[u['id']] = n
fix = {}
for f in sorted(glob.glob(os.path.join(ROOT, 'text', 'pcfix', 'pc_*.json'))):
    for u in json.load(open(f, encoding='utf-8')):
        if isinstance(u, dict) and isinstance(u.get('ja'), str) and u['ja']: fix[u['id']] = u['ja']
by = {}
for i, j in fix.items(): by.setdefault(where[i], {})[i] = j
changed = 0
for n, d in by.items():
    p = os.path.join(ROOT, 'text', 'ja', n + '.json')
    arr = json.load(open(p, encoding='utf-8'))
    for u in arr:
        if u['id'] in d and u['ja'] != d[u['id']]: u['ja'] = d[u['id']]; changed += 1
    json.dump(arr, open(p, 'w', encoding='utf-8'), ensure_ascii=False, indent=0)
print('fixes', len(fix), 'changed', changed, 'chunks', len(by))
