# text/ja/*.json (+ text/fixes.json) -> build/kjp_text.bin  (resource KJP/1: "KJPZ" u32 rawlen + LZNT1("KJP1" u32 n {u32 strref,u32 len,EUC bytes}))
#   also writes work/ja_all.json {strref: text} for tests (make_tlk / pseudo checks)
import os, json, glob, re, struct, ctypes, sys
import aurora
ROOT = os.path.normpath(os.path.join(os.path.dirname(os.path.abspath(__file__)), '..'))

def norm(j):
    j = j.replace('～', '〜').replace('－', '−').replace('—', '―').replace('∥', '‖').replace('…', '…')
    j = j.replace(' ', ' ').replace('　', '　')
    j = j.replace('“', '「').replace('”', '」') if False else j
    return j

def load_all():
    lang, T = aurora.read_tlk()
    out = {}
    src = {}
    for f in sorted(glob.glob(os.path.join(ROOT, 'text', 'chunks', '*.json'))):
        name = os.path.basename(f)[:-5]
        jf = os.path.join(ROOT, 'text', 'ja', name + '.json')
        if not os.path.exists(jf): continue
        ja = {u['id']: u['ja'] for u in json.load(open(jf, encoding='utf-8')) if isinstance(u, dict) and 'id' in u}
        for u in json.load(open(f, encoding='utf-8')):
            if u['id'] in ja and isinstance(ja[u['id']], str):
                out[u['id']] = ja[u['id']]
                src[u['id']] = u['en']
    # names that were left out as duplicates of an earlier English string
    by_en = {}
    for sr, j in out.items():
        by_en.setdefault(T[sr]['text'], j)
    # KOTOR (1) translations of identical English strings (work/k1_reuse.json, from build_units)
    for k, v in json.load(open(os.path.join(ROOT, 'work', 'k1_reuse.json'), encoding='utf-8')).items():
        sr = int(k)
        if sr not in out: out[sr] = v; by_en.setdefault(T[sr]['text'], v)
    # any other string whose English is identical to a translated one (duplicates left out of the chunks)
    for sr, x in enumerate(T):
        if sr not in out and x['text'].strip() and x['text'] in by_en: out[sr] = by_en[x['text']]
    # manual fixes
    fx = os.path.join(ROOT, 'text', 'fixes.json')
    if os.path.exists(fx):
        for k, v in json.load(open(fx, encoding='utf-8')).items(): out[int(k)] = v
    return T, out

SEP = ' ・－−-–―‐'
# spelling unification of names the translators rendered differently (tools/name_scan.py)
#   (English regex the line must contain or None, variant, canonical)
UNIFY = [
    (None, 'プラスティール', 'プラスチール'), (None, 'アブレイティブ', 'アブレーティブ'),
    (None, 'ダイアティウム', 'ダイアチウム'), (None, 'ディアチウム', 'ダイアチウム'), (None, 'マリニン', 'ムリニン'),
    (None, 'バシリスク', 'バジリスク'), (r'Ryloth', 'リロス', 'ライロス'), (None, 'オルデラーン', 'アルデラーン'),
    (None, 'パルサター', 'パルセーター'), (None, 'アーモプライ', 'アーマープライ'), (None, 'ビリディアン', 'ビリジアン'),
    (None, 'ビロシス', 'バイロシス'), (None, 'アレーマ', 'アリーマ'), (r'Archon', 'アルコン', 'アーコン'),
    (None, 'ドラジテ', 'ドラジット'), (None, 'ベノック', 'ベノク'), (None, 'イクリプス', 'エクリプス'),
    (r'Serr[eo]co', 'セロッコ', 'セレコ'), (r'Serr[eo]co', 'セローコ', 'セレコ'), (r'Serr[eo]co', 'セロコ', 'セレコ'), (r'Tienn', 'ティーン', 'ティエン'),
    (r'Rodian', 'ロディアン', 'ローディアン'), (None, 'ザイソン', 'ゼイソン'), (None, 'タエパレイ', 'タエパレー'),
    (r'Aaida', 'アーイダ', 'エイダ'), (r'Aaida', 'アイダ', 'エイダ'),
    (r'Bostuco', 'ボストコ', 'ボストゥーコ'), (r'Bostuco', 'ボスツコ', 'ボストゥーコ'),
    (r'Ossluk', 'オスラク', 'オスルク'), (r'Ossluk', 'オッスルク', 'オスルク'), (None, 'マタカイ', 'マトゥカイ'),
    (r'Nagai', 'ナーガイ', 'ナガイ'), (r'Oondar', 'オーンダー', 'オンダー'), (r'Oondar', 'ウーンダー', 'オンダー'),
    (r'Yima', 'イマ中尉', 'ヤイマ中尉'), (r'Arren', 'アーレン', 'アレン'), (r'Ludo', 'ルード・クレッシュ', 'ルド・クレッシュ'),
    (r'Vhek', 'ヴェック', 'ヴェク'), (r'Kashyyyk', 'カッシーク', 'キャッシーク'),
]
def post(sr, en, j, by_en):
    j = norm(j)
    for pat, a, b in UNIFY:
        if a in j and (pat is None or re.search(pat, en)): j = j.replace(a, b)
    # option help texts: the buttons say ON / OFF
    if re.search(r'(^|\n)\s*(ON|On|OFF|Off)\s*:', en):
        j = re.sub(r'(^|\n)(\s*)オン\s*[：:]', r'\1\2ON：', j)
        j = re.sub(r'(^|\n)(\s*)オフ\s*[：:]', r'\1\2OFF：', j)
    # area names "Taris - Upper City" -> 「タリス：上層街」 (only short labels, not sentences)
    m = re.fullmatch(r"([A-Z][A-Za-z' ]+) - ([A-Z][^.!?]*)", en.strip())
    if m and len(en) <= 60 and '：' not in j:
        head = by_en.get(m.group(1))
        if head and j.startswith(head) and len(j) > len(head) and j[len(head)] in SEP:
            j = head + '：' + j[len(head):].lstrip(SEP)
        elif j.count(' - ') == 1:
            j = j.replace(' - ', '：')
        elif j.count('−') == 1:
            j = j.replace('−', '：')
    return j

def lznt1(data):
    nt = ctypes.windll.ntdll
    ws1 = ctypes.c_ulong(); ws2 = ctypes.c_ulong()
    fmt = 2 | 0x100   # LZNT1 | ENGINE_MAXIMUM
    nt.RtlGetCompressionWorkSpaceSize(ctypes.c_ushort(fmt), ctypes.byref(ws1), ctypes.byref(ws2))
    work = ctypes.create_string_buffer(ws1.value)
    out = ctypes.create_string_buffer(len(data) + 65536)
    final = ctypes.c_ulong()
    r = nt.RtlCompressBuffer(ctypes.c_ushort(fmt), data, len(data), out, len(out), 4096, ctypes.byref(final), work)
    if r != 0: raise SystemExit('RtlCompressBuffer failed %x' % (r & 0xffffffff))
    return out.raw[:final.value]

def main():
    T, out = load_all()
    by_en = {}
    for k, v in sorted(out.items()):
        by_en.setdefault(T[k]['text'].strip(), norm(v))
    parts = []; bad = 0; final = {}
    for sr in sorted(out):
        en = T[sr]['text']; j = post(sr, en, out[sr], by_en)
        try: b = j.encode('euc_jp')
        except UnicodeEncodeError as e:
            b = j.encode('euc_jp', errors='replace'); bad += 1
            print('BAD CHAR', sr, repr(j[e.start:e.end]))
        final[sr] = j
        parts.append(struct.pack('<II', sr, len(b)) + b)
    raw = b'KJP1' + struct.pack('<I', len(parts)) + b''.join(parts)
    z = lznt1(raw)
    os.makedirs(os.path.join(ROOT, 'build'), exist_ok=True)
    open(os.path.join(ROOT, 'build', 'kjp_text.bin'), 'wb').write(b'KJPZ' + struct.pack('<I', len(raw)) + z)
    json.dump({str(k): v for k, v in final.items()}, open(os.path.join(ROOT, 'work', 'ja_all.json'), 'w', encoding='utf-8'), ensure_ascii=False)
    print('strings', len(parts), 'raw', len(raw), 'compressed', len(z), 'bad', bad)

if __name__ == '__main__':
    main()
