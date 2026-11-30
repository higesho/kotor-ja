# Build translation chunks.
#   names  : short name strings (creatures, items, places, feats, powers, 2DA names)  -> text/chunks/names_NN.json
#   misc   : other non-dialog strings (descriptions, UI, journal, scripts)          -> text/chunks/misc_NN.json
#   dlg    : dialog trees grouped by conversation                                 -> text/chunks/dlg_NNN.json
# unit: {"id": strref, "en": ..., "who"?: speaker, "kind"?: ..., "terms"?: {en: ja}}
import aurora, json, os, re, glob, collections, sys
ROOT = os.path.normpath(os.path.join(os.path.dirname(os.path.abspath(__file__)), '..'))
G = aurora.GAME
lang, T = aurora.read_tlk()
def tx(i): return T[i]['text'] if 0 <= i < len(T) else ''

NAME_FIELDS = {'FirstName': 'creature', 'LastName': 'creature', 'LocalizedName': 'object', 'LocName': 'object',
               'Name': 'name', 'Mod_Name': 'name'}
GFFEXT = {'are', 'ifo', 'git', 'uti', 'utc', 'dlg', 'utt', 'uts', 'ute', 'utd', 'utp', 'utm', 'utw', 'jrl', 'gui', 'fac', 'itp', 'bic', 'ptm', 'ptt', 'gff'}
kind = {}
ext_kind = {'utc': 'creature', 'uti': 'item', 'utp': 'placeable', 'utd': 'door', 'utm': 'store', 'are': 'area', 'jrl': 'journal title', 'utt': 'trigger', 'utw': 'waypoint'}

def walk(v, ext, lab=''):
    if isinstance(v, dict):
        if 'strref' in v and 'subs' in v:
            sr = v['strref']
            if lab in NAME_FIELDS and sr not in (0xffffffff, -1) and sr < len(T):
                kind.setdefault(sr, ext_kind.get(ext, NAME_FIELDS[lab]))
            return
        for k, x in v.items():
            if k != '__id': walk(x, ext, k)
    elif isinstance(v, list):
        for x in v: walk(x, ext, lab)

def scan(name, ext, data):
    if ext in ('utc', 'uti', 'utp', 'utd', 'utm', 'are', 'jrl'):
        try: ft, r = aurora.read_gff(data)
        except Exception: return
        if ext == 'jrl':
            for c in r.get('Categories', []):
                n = c.get('Name', {})
                if isinstance(n, dict) and n.get('strref', 0xffffffff) < len(T): kind.setdefault(n['strref'], 'journal title')
            return
        walk(r, ext)

for n, e, get, bif in aurora.all_key_res():
    if e in ('utc', 'uti', 'utp', 'utd', 'utm', 'are', 'jrl'): scan(n, e, get())
for f in glob.glob(G + '/modules/*'):
    low = f.lower()
    try: res = aurora.read_rim(f) if low.endswith('.rim') else aurora.read_erf(f)
    except Exception: continue
    for n, e, d in res: scan(n, e, d)
# 2DA name columns
two = {}
for n, e, get, bif in aurora.all_key_res():
    if e == '2da': two[n] = get()
for f in glob.glob(G + '/override/*.2da'):
    two[os.path.basename(f)[:-4].lower()] = open(f, 'rb').read()
NAMECOLS = {('classes', 'name'): 'class', ('skills', 'name'): 'skill', ('feat', 'name'): 'feat', ('spells', 'name'): 'force power / item ability',
            ('baseitems', 'name'): 'item type', ('modulesave', 'areaname'): 'area', ('placeables', 'strref'): 'placeable', ('genericdoors', 'strref'): 'door',
            ('traps', 'name'): 'trap', ('traps', 'trapname'): 'trap', ('racialtypes', 'name'): 'race', ('gender', 'name'): 'gender',
            ('bindablekeys', 'keynamestrref'): 'key binding', ('poison', 'name'): 'poison', ('itempropdef', 'name'): 'item property',
            ('itemprops', 'stringref'): 'item property', ('difficultyopt', 'name'): 'difficulty', ('aiscripts', 'name_strref'): 'AI mode'}
for (tab, col), k in NAMECOLS.items():
    if tab not in two: continue
    cols, rows = aurora.read_2da(two[tab])
    for r in rows:
        v = r.get(col, '')
        if v.isdigit() and int(v) < len(T): kind[int(v)] = k
for tab in two:
    if tab.startswith('iprp_'):
        cols, rows = aurora.read_2da(two[tab])
        for r in rows:
            v = r.get('name', '')
            if v.isdigit() and int(v) < len(T): kind.setdefault(int(v), 'item property value')

def junk(s):
    t = s.strip()
    if not t: return True
    if re.fullmatch(r'[a-z0-9_\-]+', t) or re.fullmatch(r'[A-Z0-9_]+_[A-Z0-9_]+', t): return True
    if re.fullmatch(r'[\d\s.,+\-/%]+', t): return True
    if re.search(r'(?i)not? actual text|do not translate', t): return True
    if not re.sub(r'\{[^{}]*\}', '', t).strip(): return True      # only hidden {developer notes}
    return False

def save(name, units):
    os.makedirs(ROOT + '/text/chunks', exist_ok=True)
    json.dump(units, open(ROOT + '/text/chunks/' + name + '.json', 'w', encoding='utf-8'), ensure_ascii=False, indent=1)

convs = json.load(open(ROOT + '/text/src/dialogs.json', encoding='utf-8'))
dlg_srs = set(l['sr'] for c in convs for l in c['lines'])

# KOTOR (1) translations of identical English strings are reused as they are (work/k1_reuse.json, read by make_data)
K1 = os.path.normpath(os.path.join(G, '..', 'swkotor', '_jp'))
def k1_reuse():
    import importlib.util
    spec = importlib.util.spec_from_file_location('aurora1', os.path.join(K1, 'tools', 'aurora.py'))
    a1 = importlib.util.module_from_spec(spec); spec.loader.exec_module(a1)
    T1 = a1.read_tlk()[1]
    ja1 = json.load(open(os.path.join(K1, 'work', 'ja_all.json'), encoding='utf-8'))
    by_en = {}
    for k, v in ja1.items():
        en = T1[int(k)]['text']
        if en.strip() and v.strip() != en.strip(): by_en.setdefault(en, v)
    return {i: by_en[x['text']] for i, x in enumerate(T) if x['text'] in by_en}
_kp = ROOT + '/work/k1_reuse.json'
if not os.path.exists(_kp):
    json.dump({str(k): v for k, v in k1_reuse().items()}, open(_kp, 'w', encoding='utf-8'), ensure_ascii=False)
reuse = {int(k) for k in json.load(open(_kp, encoding='utf-8'))}

# ---- names ----
names = [{'id': sr, 'en': tx(sr), 'kind': k} for sr, k in sorted(kind.items())
         if not junk(tx(sr)) and sr not in dlg_srs and sr not in reuse and len(tx(sr)) <= 80 and '\n' not in tx(sr).strip()]
seen = set(); nm = []
for u in names:
    if u['en'] in seen: u['same_as_earlier'] = True
    seen.add(u['en']); nm.append(u)
name_ids = set(u['id'] for u in nm)
# ---- misc ----
misc = [{'id': i, 'en': x['text']} for i, x in enumerate(T) if i not in dlg_srs and i not in name_ids and i not in reuse and not junk(x['text'])]

if __name__ == '__main__':
    what = sys.argv[1] if len(sys.argv) > 1 else 'stats'
    print('names', len(nm), 'words', sum(len(u['en'].split()) for u in nm))
    print('misc', len(misc), 'words', sum(len(u['en'].split()) for u in misc))
    if what == 'names':
        uniq = [u for u in nm if not u.get('same_as_earlier')]
        N = 400
        for k in range(0, len(uniq), N): save('names_%02d' % (k // N + 1), uniq[k:k + N])
        print('chunks', (len(uniq) + N - 1) // N)
    if what == 'rest':
        import terms
        TD = terms.all_terms()
        def finish(name, units):
            txt = '\n'.join(u['en'] for u in units)
            t = terms.find(txt, TD)
            if t: units[0]['terms'] = t
            save(name, units)
        # dialogs: whole conversations, ~3500 words per chunk
        LIM = 3500
        cur, cw, n = [], 0, 0
        def flush():
            global cur, cw, n
            if cur:
                n += 1; finish('dlg_%03d' % n, cur); cur, cw = [], 0
        for c in convs:
            lines = [l for l in c['lines'] if not l['dup'] and not junk(l['en']) and l['sr'] not in reuse]
            if not lines: continue
            words = sum(len(l['en'].split()) for l in lines)
            if cw and cw + words > LIM: flush()
            for l in lines:
                cur.append({'id': l['sr'], 'en': l['en'], 'who': l['who'], 'c': c['dlg']})
                cw += len(l['en'].split())
                if cw >= LIM * 1.4: flush()
        flush()
        nd = n
        # misc by strref order
        n = 0; cur, cw = [], 0
        for u in misc:
            cur.append({'id': u['id'], 'en': u['en']}); cw += len(u['en'].split())
            if cw >= LIM or len(cur) >= 300:
                n += 1; finish('misc_%03d' % n, cur); cur, cw = [], 0
        if cur: n += 1; finish('misc_%03d' % n, cur)
        print('dlg chunks', nd, 'misc chunks', n)
    json.dump({'names': [u['id'] for u in nm], 'misc': [u['id'] for u in misc]}, open(ROOT + '/work/groups.json', 'w'))
