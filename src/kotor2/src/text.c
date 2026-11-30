/* dialog.tlk: the translated TLK is built at runtime from the user's own dialog.tlk and the
   translation table embedded in this DLL (resource KJP/1, LZNT1-compressed), cached in
   %TEMP%\Kotor2JP, and opened instead of the original (CreateFileA hook). */
#include "kjp.h"
#include <stdio.h>
#include <stdlib.h>

static char g_tlk[MAX_PATH];     /* path of the Japanese TLK to open instead of dialog.tlk */

typedef LONG (WINAPI *RtlDecompressBufferFn)(USHORT, PUCHAR, ULONG, PUCHAR, ULONG, PULONG);

static uint8_t *load_table(DWORD *outlen)
{
    HRSRC r = FindResourceA(g_self, MAKEINTRESOURCEA(1), "KJP");
    const uint8_t *p;
    DWORD n, raw;
    ULONG got = 0;
    uint8_t *out;
    RtlDecompressBufferFn dec;
    if (!r) return NULL;
    p = (const uint8_t *)LockResource(LoadResource(g_self, r));
    n = SizeofResource(g_self, r);
    if (n < 8 || memcmp(p, "KJPZ", 4)) return NULL;
    raw = *(const uint32_t *)(p + 4);
    out = (uint8_t *)malloc(raw + 16);
    dec = (RtlDecompressBufferFn)GetProcAddress(GetModuleHandleA("ntdll.dll"), "RtlDecompressBuffer");
    if (!out || !dec || dec(2 /* COMPRESSION_FORMAT_LZNT1 */, out, raw, (PUCHAR)p + 8, n - 8, &got) != 0 || got != raw) {
        free(out);
        return NULL;
    }
    *outlen = raw;
    return out;
}

static uint8_t *read_file(const char *path, DWORD *len)
{
    HANDLE h = CreateFileA(path, GENERIC_READ, FILE_SHARE_READ, NULL, OPEN_EXISTING, 0, NULL);
    DWORD n, got = 0;
    uint8_t *b;
    if (h == INVALID_HANDLE_VALUE) return NULL;
    n = GetFileSize(h, NULL);
    b = (uint8_t *)malloc(n + 1);
    if (b && !ReadFile(h, b, n, &got, NULL)) got = 0;
    CloseHandle(h);
    if (!b || got != n) { free(b); return NULL; }
    *len = n;
    return b;
}

#pragma pack(push, 1)
typedef struct { uint32_t flags; char snd[16]; uint32_t vv, vp, off, len; float slen; } TlkEnt;
#pragma pack(pop)

/* table: "KJP1" u32 count, then count x { u32 strref, u32 len, bytes } */
static int build_tlk(const char *orig, const char *out)
{
    DWORD olen = 0, tlen = 0, i, n, sofs, pos = 0, cnt;
    uint8_t *o = read_file(orig, &olen), *t = load_table(&tlen), *strs = NULL, *tp;
    const uint8_t **rep = NULL;
    uint32_t *replen = NULL;
    TlkEnt *ents;
    FILE *f;
    int ok = 0;
    if (!o || !t || olen < 20 || memcmp(o, "TLK V3.0", 8) || memcmp(t, "KJP1", 4)) goto done;
    n = *(uint32_t *)(o + 12);
    sofs = *(uint32_t *)(o + 16);
    if (20 + n * 40 > olen) goto done;
    rep = (const uint8_t **)calloc(n, sizeof *rep);
    replen = (uint32_t *)calloc(n, 4);
    cnt = *(uint32_t *)(t + 4);
    tp = t + 8;
    for (i = 0; i < cnt && tp + 8 <= t + tlen; i++) {
        uint32_t sr = ((uint32_t *)tp)[0], l = ((uint32_t *)tp)[1];
        if (sr < n) { rep[sr] = tp + 8; replen[sr] = l; }
        tp += 8 + l;
    }
    ents = (TlkEnt *)malloc(n * 40);
    memcpy(ents, o + 20, n * 40);
    f = fopen(out, "wb");
    if (!f) goto done;
    {
        uint32_t hdr[5];
        memcpy(hdr, o, 20);
        hdr[4] = 20 + n * 40;
        fwrite(hdr, 20, 1, f);
    }
    /* string data after the entry table: compute offsets first */
    for (i = 0; i < n; i++) {
        uint32_t l = rep[i] ? replen[i] : ((ents[i].flags & 1) ? ents[i].len : 0);
        if (rep[i]) ents[i].flags |= 1;
        ents[i].off = pos;
        ents[i].len = l;
        pos += l;
    }
    fwrite(ents, 40, n, f);
    for (i = 0; i < n; i++) {
        const TlkEnt *e0 = (const TlkEnt *)(o + 20) + i;
        if (rep[i]) fwrite(rep[i], 1, replen[i], f);
        else if ((e0->flags & 1) && e0->len && sofs + e0->off + e0->len <= olen) fwrite(o + sofs + e0->off, 1, e0->len, f);
        else if (ents[i].len) { static const uint8_t z[64]; uint32_t l = ents[i].len; while (l) { uint32_t k = l > 64 ? 64 : l; fwrite(z, 1, k, f); l -= k; } }
    }
    ok = !ferror(f);
    fclose(f);
    free(ents);
done:
    free(o); free(t); free(rep); free(replen); free(strs);
    if (!ok) DeleteFileA(out);
    return ok;
}

void text_init(void)
{
    char game[MAX_PATH], orig[MAX_PATH], dir[MAX_PATH], out[MAX_PATH], *p;
    WIN32_FILE_ATTRIBUTE_DATA fa;
    HRSRC r;
    DWORD stamp = 0;
#ifdef KJP_TEST
    if (GetEnvironmentVariableA("KJP_TLK", g_tlk, sizeof g_tlk)) return;
#endif
    GetModuleFileNameA(NULL, game, MAX_PATH);
    p = strrchr(game, '\\');
    if (p) p[1] = 0;
    sprintf(orig, "%sdialog.tlk", game);
    if (!GetFileAttributesExA(orig, GetFileExInfoStandard, &fa)) return;
    r = FindResourceA(g_self, MAKEINTRESOURCEA(1), "KJP");
    if (!r) return;
    {   /* cache key: table checksum + original size/time */
        const uint8_t *q = (const uint8_t *)LockResource(LoadResource(g_self, r));
        DWORD i, n = SizeofResource(g_self, r);
        stamp = 2166136261u;
        for (i = 0; i < n; i += 61) stamp = (stamp ^ q[i]) * 16777619u;
        stamp ^= n;
    }
    GetTempPathA(MAX_PATH, dir);
    strcat(dir, "Kotor2JP");
    CreateDirectoryA(dir, NULL);
    sprintf(out, "%s\\dialog_%08x_%08x_%08x.tlk", dir, stamp, fa.nFileSizeLow, fa.ftLastWriteTime.dwLowDateTime);
    if (GetFileAttributesA(out) == INVALID_FILE_ATTRIBUTES) {
        char tmp[MAX_PATH];
        WIN32_FIND_DATAA fd;
        HANDLE fh;
        char pat[MAX_PATH];
        sprintf(pat, "%s\\dialog_*.tlk", dir);       /* drop caches of older versions */
        fh = FindFirstFileA(pat, &fd);
        if (fh != INVALID_HANDLE_VALUE) {
            do { char old[MAX_PATH]; sprintf(old, "%s\\%s", dir, fd.cFileName); DeleteFileA(old); } while (FindNextFileA(fh, &fd));
            FindClose(fh);
        }
        sprintf(tmp, "%s.%u.tmp", out, GetCurrentProcessId());
        if (!build_tlk(orig, tmp)) { dlog("tlk build failed"); return; }
        if (!MoveFileA(tmp, out)) { DeleteFileA(tmp); if (GetFileAttributesA(out) == INVALID_FILE_ATTRIBUTES) return; }
    }
    strcpy(g_tlk, out);
    dlog("tlk %s", g_tlk);
}

static int is_tlk(const char *name)
{
    const char *b = name, *p;
    for (p = name; *p; p++) if (*p == '\\' || *p == '/') b = p + 1;
    return !_stricmp(b, "dialog.tlk");
}

HANDLE text_open_hook(const char *name, DWORD acc, DWORD share, LPSECURITY_ATTRIBUTES sa, DWORD disp, DWORD flags, HANDLE tmpl)
{
    static int inited;
    if (!name || !is_tlk(name) || (acc & GENERIC_WRITE)) return NULL;
    if (!inited) { inited = 1; text_init(); }   /* first open: build (or find) the cached Japanese TLK */
    if (!g_tlk[0]) return NULL;
    dlog("tlk redirect %s -> %s", name, g_tlk);
    return CreateFileA(g_tlk, acc, share | FILE_SHARE_READ, sa, disp, flags, tmpl);
}
