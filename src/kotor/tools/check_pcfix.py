# check text/pcfix/NAME.json against work/pcfix/NAME.json
import json, os, re, sys
ROOT = os.path.normpath(os.path.join(os.path.dirname(os.path.abspath(__file__)), '..'))
BAD = re.compile(r'俺|お前|僕|あたし|わし|あんた|だぜ|(?<!な)ぜ[。！？」]|ぞ[。！？」]|ぞ$|(?<!な)ぜ$')
def check(name):
    src = json.load(open(os.path.join(ROOT, 'work', 'pcfix', name + '.json'), encoding='utf-8'))
    try: out = json.load(open(os.path.join(ROOT, 'text', 'pcfix', name + '.json'), encoding='utf-8'))
    except Exception as e: print(name, 'JSON ERROR', e); return 1
    got = {u.get('id'): u.get('ja') for u in out if isinstance(u, dict)}
    bad = 0
    for u in src:
        j = got.get(u['id'])
        if not isinstance(j, str) or not j: print(name, u['id'], 'MISSING'); bad += 1; continue
        if BAD.search(j): print(name, u['id'], 'STILL GENDERED:', BAD.search(j).group(0), '|', j); bad += 1
        if re.findall(r'<[^>]+>', u['en']) and sorted(re.findall(r'<[^>]+>', j)) != sorted(re.findall(r'<[^>]+>', u['ja'])): print(name, u['id'], 'TOKENS CHANGED'); bad += 1
        if j.count('\n') != u['ja'].count('\n'): print(name, u['id'], 'LINE BREAKS CHANGED'); bad += 1
        try: j.encode('euc_jp')
        except UnicodeEncodeError: print(name, u['id'], 'CHARACTER NOT IN JIS X 0208'); bad += 1
    print(name, 'OK' if not bad else '%d problems' % bad)
    return bad
if __name__ == '__main__':
    for n in sys.argv[1:]: check(n)
