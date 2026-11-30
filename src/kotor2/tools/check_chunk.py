# Check translated chunks:  python tools/check_chunk.py NAME [NAME..]
#   text/chunks/NAME.json (English units) vs text/ja/NAME.json ([{"id":..,"ja":..}])
import sys, os, json, re
ROOT = os.path.normpath(os.path.join(os.path.dirname(os.path.abspath(__file__)), '..'))
TOK = re.compile(r'<[^<>]{1,40}>')
BR = re.compile(r'\{[^{}]*\}')
JP = re.compile(r'[぀-ヿ一-鿿]')

def norm(j):
    return j.replace('～', '〜').replace('－', '−').replace('—', '―').replace('∥', '‖').replace('¢', '¢').replace('£', '£').replace('¬', '¬')

def internal(s):
    t = re.sub(r'\{[^{}]*\}|<[^<>]*>', '', s).strip()      # hidden notes and tokens do not count
    if not t: return True
    if re.fullmatch(r'[A-Za-z]*\d[\w\-]*|[A-Z0-9]+-[A-Z0-9]+', t): return True              # model numbers HK-50, 3CFD, IT-31
    if ' ' not in t and re.search(r'[a-z][A-Z]', t): return True                                # CamelCase labels MaidInvis
    if re.search(r'(?i)\binvis\b|\bPH\b|placeholder|\bCS\b|\bcheat\b|\btemp\b', t): return True
    return bool(re.fullmatch(r'[a-z0-9_\-]+', t) or re.fullmatch(r'[A-Z0-9_]+_[A-Z0-9_]+', t) or re.search(r'(?i)not actual text|do not translate', t)
                or '_' in t or re.match(r'(?i)error|bad strref|null |temp|test|debug|dummy|placeholder|unused', t) or not re.search(r'[a-z]', t)
                or re.fullmatch(r'[A-Za-z]{2,5}\d*', t))

def check(name, quiet=False):
    src = json.load(open(os.path.join(ROOT, 'text', 'chunks', name + '.json'), encoding='utf-8'))
    p = os.path.join(ROOT, 'text', 'ja', name + '.json')
    if not os.path.exists(p):
        print(name, 'NO OUTPUT'); return 1
    try:
        out = json.load(open(p, encoding='utf-8'))
    except Exception as e:
        print(name, 'BAD JSON', e); return 1
    ja = {}
    for u in out:
        if not isinstance(u, dict) or 'id' not in u or 'ja' not in u:
            print(name, 'bad entry', str(u)[:80]); continue
        ja[u['id']] = u['ja']
    errs = 0
    for u in src:
        i, en = u['id'], u['en']
        if i not in ja:
            print(name, i, 'MISSING'); errs += 1; continue
        j = ja[i]
        if not isinstance(j, str):
            print(name, i, 'not a string'); errs += 1; continue
        if sorted(TOK.findall(en)) != sorted(TOK.findall(j)):
            print(name, i, 'TOKENS <..> must be kept exactly:', TOK.findall(en), '->', TOK.findall(j)); errs += 1
        if en.count('\n') != j.count('\n') and abs(en.count('\n') - j.count('\n')) > 0:
            if en.strip('\n').count('\n') != j.strip('\n').count('\n'):
                print(name, i, 'NEWLINES %d -> %d (keep the line breaks \\n)' % (en.count('\n'), j.count('\n'))); errs += 1
        if not j.strip() and en.strip():
            print(name, i, 'EMPTY'); errs += 1
        if not internal(en) and re.search(r'[A-Za-z]{3}', en) and not JP.search(j) and j.strip() == en.strip() and len(en) > 3:
            if not re.fullmatch(r"[A-Z0-9\-' ]{2,}|HK-47|T3-M4", en.strip()):
                print(name, i, 'UNTRANSLATED? (copy of the English):', en[:60]); errs += 1
        if re.search(r'[｡-ﾟ]', j):
            print(name, i, 'half-width katakana is not allowed'); errs += 1
        try:
            norm(j).encode('euc_jp')
        except UnicodeEncodeError as e:
            print(name, i, 'CHAR not displayable (not JIS X 0208):', repr(j[e.start:e.end])); errs += 1
    extra = set(ja) - {u['id'] for u in src}
    if extra: print(name, 'unknown ids', sorted(extra)[:10]); errs += 1
    if not quiet or errs: print(name, 'OK' if not errs else '%d problems' % errs, '(%d/%d)' % (len(ja), len(src)))
    return errs

if __name__ == '__main__':
    bad = 0
    for n in sys.argv[1:]: bad += check(n) > 0
    sys.exit(1 if bad else 0)
