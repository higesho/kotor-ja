# pseudo-Japanese TLK: every string -> kana/kanji of similar display width, tokens kept. work/pseudo_dialog.tlk
import aurora, re, make_tlk, os
lang, T = aurora.read_tlk()
KANA = 'アイウエオカキクケコサシスセソタチツテトナニヌネノハヒフヘホマミムメモヤユヨラリルレロワン'
KANJI = '日本語表示試験文字列会話選択肢装備所持品記録地図設定共和国銀河騎士'
def word(w, i):
    n = max(1, (len(w) + 1) // 2)
    return ''.join((KANJI if (i + k) % 3 == 0 else KANA)[(i * 7 + k * 3) % len(KANJI if (i + k) % 3 == 0 else KANA)] for k in range(n))
def pseudo(s, sr):
    out = []; i = 0
    for part in re.split(r'(<[^<>]{1,40}>|\n|\s+)', s):
        if not part: continue
        if part.startswith('<') or part == '\n': out.append(part); continue
        if part.isspace(): continue
        t = part.replace('...', '……').replace('.', '。').replace(',', '、').replace('?', '？').replace('!', '！')
        core = re.sub(r'[^A-Za-z0-9]', '', t)
        tail = ''.join(ch for ch in t if ch in '。、？！……')
        out.append((word(core, i) if core and not core.isdigit() else core) + tail); i += 1
    return '%d:' % sr + ''.join(out)
repl = {}
for i, x in enumerate(T):
    if x['text'].strip(): repl[i] = pseudo(x['text'], i)
make_tlk.build(os.path.join(aurora.GAME, 'dialog.tlk'), repl, os.path.join(aurora.GAME, '_jp', 'work', 'pseudo_dialog.tlk'))
print(repl[1586], repl[42]); print(repl[10240][:120])
