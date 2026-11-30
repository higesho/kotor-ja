/* Japanese subtitles for the Bink movies (KOTOR / KOTOR II, shared source).
   binkw32 imports are hooked in the exe's IAT:
     BinkOpen          -> which movie is playing (table in moviesub_data.h, made by tools/gen_moviesub.py)
     BinkCopyToBuffer  -> after Bink writes the frame into the BinkBuffer surface, the subtitle is drawn
                          into that surface (in movie pixels; the buffer blit scales it to the window)
     BinkClose         -> forget the movie
   Bink may copy only the changed blocks of a frame, so the pixels under the subtitle area are saved
   after each copy and put back before the next one. */
#include "kjp.h"
#include <stdlib.h>
#include <string.h>

typedef struct { int t0, t1; const wchar_t *s; } MSub;          /* times in ms */
enum { M_BAND = 0, M_TOP = 1, M_BOTTOM = 2 };
typedef struct {
    const char *name;           /* movie file name without .bik (case-insensitive) */
    int mode;                   /* M_BAND: clear the band y0..y1 (burned-in English) and write there;
                                   M_TOP / M_BOTTOM: darkened box at the top / bottom of the picture */
    int y0, y1;                 /* M_BAND: band rows; boxes: y0 = margin from the edge, y1 = box height */
    int font;                   /* font height in movie pixels */
    unsigned color;             /* 0xRRGGBB */
    const MSub *subs; int n;
} MMovie;
#include "moviesub_data.h"

typedef void *HBINK;
typedef HBINK (WINAPI *OpenFn)(const char *, unsigned);
typedef int (WINAPI *CopyFn)(HBINK, void *, int, unsigned, unsigned, unsigned, unsigned);
typedef void (WINAPI *CloseFn)(HBINK);
static OpenFn o_open;
static CopyFn o_copy;
static CloseFn o_close;

static HBINK g_bink;
static const MMovie *g_mv;
static int g_cur = -2;                 /* subtitle index of the mask below (-1: none) */
static uint8_t *g_mask, *g_edge;       /* text / outline alpha, g_mw x g_mh */
static int g_mw, g_mh, g_bx0, g_by0, g_bx1, g_by1;   /* mask size; box rect (movie pixels) */
static uint8_t *g_save; static int g_save_n, g_save_y0, g_save_y1, g_saved; static void *g_save_dst;
static int g_fontreg;

static void font_reg(void)
{
    HRSRC r;
    if (g_fontreg) return;
    g_fontreg = 1;
    r = FindResourceA(g_self, MAKEINTRESOURCEA(2), "KJP");
    if (r) {
        DWORD n = 0;
        AddFontMemResourceEx(LockResource(LoadResource(g_self, r)), SizeofResource(g_self, r), NULL, &n);
    }
}

/* render subtitle k of the current movie into g_mask / g_edge (w = movie width) */
static void render_sub(int k, int w, int h)
{
    const MMovie *m = g_mv;
    BITMAPINFO bi; void *bits; HDC dc; HBITMAP bm, obm; HFONT f, of;
    RECT rc = { 0, 0, w - 16, 0 };
    int x, y, th, ay0, ay1, tw;
    free(g_mask); free(g_edge); g_mask = g_edge = NULL;
    g_cur = k;
    if (k < 0) return;
    if (m->mode == M_BAND) { ay0 = m->y0; ay1 = m->y1; }
    else if (m->mode == M_TOP) { ay0 = m->y0; ay1 = m->y0 + m->y1; }
    else { ay1 = h - m->y0; ay0 = ay1 - m->y1; }
    if (ay0 < 0) ay0 = 0;
    if (ay1 > h) ay1 = h;
    g_mw = w; g_mh = ay1 - ay0;
    if (g_mh <= 0) return;
    font_reg();
    memset(&bi, 0, sizeof bi);
    bi.bmiHeader.biSize = sizeof bi.bmiHeader;
    bi.bmiHeader.biWidth = w; bi.bmiHeader.biHeight = -g_mh;
    bi.bmiHeader.biPlanes = 1; bi.bmiHeader.biBitCount = 32;
    dc = CreateCompatibleDC(NULL);
    bm = CreateDIBSection(dc, &bi, DIB_RGB_COLORS, &bits, NULL, 0);
    if (!bm) { DeleteDC(dc); return; }
    obm = (HBITMAP)SelectObject(dc, bm);
    f = CreateFontW(-m->font, 0, 0, 0, FW_BOLD, 0, 0, 0, DEFAULT_CHARSET, OUT_TT_ONLY_PRECIS, CLIP_DEFAULT_PRECIS,
                    ANTIALIASED_QUALITY, DEFAULT_PITCH, L"BIZ UDPGothic");
    of = (HFONT)SelectObject(dc, f);
    SetBkMode(dc, TRANSPARENT); SetTextColor(dc, RGB(255, 255, 255));
    memset(bits, 0, (size_t)w * g_mh * 4);
    DrawTextW(dc, m->subs[k].s, -1, &rc, DT_CENTER | DT_NOPREFIX | DT_CALCRECT);
    th = rc.bottom - rc.top; tw = rc.right - rc.left;
    rc.left = (w - tw) / 2; rc.right = rc.left + tw;
    rc.top = (g_mh - th) / 2; rc.bottom = rc.top + th;
    DrawTextW(dc, m->subs[k].s, -1, &rc, DT_CENTER | DT_NOPREFIX);
    GdiFlush();
    g_mask = (uint8_t *)malloc((size_t)w * g_mh);
    g_edge = (uint8_t *)calloc((size_t)w * g_mh, 1);
    for (y = 0; y < g_mh; y++)
        for (x = 0; x < w; x++) g_mask[y * w + x] = ((uint8_t *)bits)[(y * w + x) * 4 + 1];
    /* outline: 2-pixel dilation of the text */
    for (y = 0; y < g_mh; y++)
        for (x = 0; x < w; x++) {
            int dx, dy, v = 0;
            for (dy = -2; dy <= 2; dy++)
                for (dx = -2; dx <= 2; dx++) {
                    int xx = x + dx, yy = y + dy;
                    if (xx >= 0 && yy >= 0 && xx < w && yy < g_mh && g_mask[yy * w + xx] > v) v = g_mask[yy * w + xx];
                }
            g_edge[y * w + x] = (uint8_t)v;
        }
    g_bx0 = rc.left - m->font / 2; g_bx1 = rc.right + m->font / 2;
    g_by0 = ay0 + rc.top - m->font / 4; g_by1 = ay0 + rc.bottom + m->font / 4;
    if (g_bx0 < 0) g_bx0 = 0;
    if (g_bx1 > w) g_bx1 = w;
    if (g_by0 < ay0) g_by0 = ay0;
    if (g_by1 > ay1) g_by1 = ay1;
    g_by0 -= ay0; g_by1 -= ay0;       /* box rows relative to the mask */
    SelectObject(dc, of); DeleteObject(f);
    SelectObject(dc, obm); DeleteObject(bm); DeleteDC(dc);
    g_mh = ay1 - ay0; g_save_y0 = ay0;
}

/* pixel access for the BinkBuffer surface types */
static int bpp_of(unsigned type)
{
    switch (type) {
    case 3: case 4: case 5: case 6: return 4;
    case 1: case 2: return 3;
    case 7: case 8: case 9: case 10: case 11: case 12: return 2;
    }
    return 0;
}
static void get_px(const uint8_t *p, unsigned type, int *r, int *g, int *b)
{
    unsigned v;
    switch (type) {
    case 3: case 5: case 1: *b = p[0]; *g = p[1]; *r = p[2]; return;
    case 4: case 6: case 2: *r = p[0]; *g = p[1]; *b = p[2]; return;
    case 10: v = *(const uint16_t *)p; *r = (v >> 8) & 0xf8; *g = (v >> 3) & 0xfc; *b = (v << 3) & 0xf8; return;
    case 9: case 8: v = *(const uint16_t *)p; *r = (v >> 7) & 0xf8; *g = (v >> 2) & 0xf8; *b = (v << 3) & 0xf8; return;
    default: *r = *g = *b = 0;
    }
}
static void put_px(uint8_t *p, unsigned type, int r, int g, int b)
{
    switch (type) {
    case 3: case 5: case 1: p[0] = (uint8_t)b; p[1] = (uint8_t)g; p[2] = (uint8_t)r; return;
    case 4: case 6: case 2: p[0] = (uint8_t)r; p[1] = (uint8_t)g; p[2] = (uint8_t)b; return;
    case 10: *(uint16_t *)p = (uint16_t)(((r & 0xf8) << 8) | ((g & 0xfc) << 3) | (b >> 3)); return;
    case 9: *(uint16_t *)p = (uint16_t)(((r & 0xf8) << 7) | ((g & 0xf8) << 2) | (b >> 3)); return;
    case 8: *(uint16_t *)p = (uint16_t)(0x8000 | ((r & 0xf8) << 7) | ((g & 0xf8) << 2) | (b >> 3)); return;
    }
}

#ifdef KJP_TEST
/* test: KJP_MOVIE=name plays that movie in place of the first one; KJP_MOVIEDUMP=ms,ms,... writes
   <log dir>\mv_<name>_<ms>.bmp of the frame (after the subtitle) when the movie passes each time */
static char g_dump[256]; static int g_dumped;
static void dump_frame(uint8_t *base, int pitch, unsigned type, int w, int h, int ms)
{
    char path[MAX_PATH], dir[MAX_PATH]; BITMAPFILEHEADER fh; BITMAPINFOHEADER ih; HANDLE f; DWORD wr; int x, y, bpp = bpp_of(type);
    int stride = (w * 3 + 3) & ~3; uint8_t *row = (uint8_t *)calloc(stride, 1);
    if (!GetEnvironmentVariableA("KJP_LOG", dir, sizeof dir)) return;
    { char *s = strrchr(dir, '\\'); if (s) *s = 0; }
    wsprintfA(path, "%s\\mv_%s_%d.bmp", dir, g_mv->name, ms);
    f = CreateFileA(path, GENERIC_WRITE, 0, NULL, CREATE_ALWAYS, 0, NULL);
    if (f == INVALID_HANDLE_VALUE) { free(row); return; }
    memset(&fh, 0, sizeof fh); memset(&ih, 0, sizeof ih);
    fh.bfType = 0x4d42; fh.bfOffBits = sizeof fh + sizeof ih; fh.bfSize = fh.bfOffBits + stride * h;
    ih.biSize = sizeof ih; ih.biWidth = w; ih.biHeight = -h; ih.biPlanes = 1; ih.biBitCount = 24;
    WriteFile(f, &fh, sizeof fh, &wr, NULL); WriteFile(f, &ih, sizeof ih, &wr, NULL);
    for (y = 0; y < h; y++) {
        for (x = 0; x < w; x++) { int r, g, b; get_px(base + y * pitch + x * bpp, type, &r, &g, &b); row[x * 3] = (uint8_t)b; row[x * 3 + 1] = (uint8_t)g; row[x * 3 + 2] = (uint8_t)r; }
        WriteFile(f, row, stride, &wr, NULL);
    }
    CloseHandle(f); free(row);
    dlog("movie dump %s", path);
}
#endif

static HBINK WINAPI h_open(const char *name, unsigned flags)
{
    const char *b = name, *s;
    char nm[64]; int i, n;
    HBINK r;
#ifdef KJP_TEST
    static int once; char alt[MAX_PATH], want[64];
    if (!once && GetEnvironmentVariableA("KJP_MOVIE", want, sizeof want)) {
        once = 1; wsprintfA(alt, "movies\\%s.bik", want); name = alt; b = name;
        GetEnvironmentVariableA("KJP_MOVIEDUMP", g_dump, sizeof g_dump); g_dumped = 0;
    }
#endif
    r = o_open(name, flags);
    for (s = name; *s; s++) if (*s == '\\' || *s == '/') b = s + 1;
    for (n = 0; b[n] && b[n] != '.' && n < 63; n++) nm[n] = b[n];
    nm[n] = 0;
    g_bink = r; g_mv = NULL; g_cur = -2; g_saved = 0;
    for (i = 0; i < (int)(sizeof g_movies / sizeof *g_movies); i++)
        if (!_stricmp(nm, g_movies[i].name)) { g_mv = &g_movies[i]; break; }
    dlog("BinkOpen %s -> %p %s", name, r, g_mv ? "subtitled" : "");
    return r;
}

static void WINAPI h_close(HBINK b)
{
    if (b == g_bink) { g_bink = NULL; g_mv = NULL; g_saved = 0; free(g_save); g_save = NULL; g_save_n = 0; render_sub(-1, 0, 0); }
    o_close(b);
}

static int WINAPI h_copy(HBINK b, void *dest, int pitch, unsigned dh, unsigned dx, unsigned dy, unsigned flags)
{
    const MMovie *m = g_mv;
    unsigned type = flags & 0xf;
    int bpp = bpp_of(type), w, h, ms, k, x, y, ret;
    uint8_t *base;
    unsigned *hb = (unsigned *)b;
    if (b != g_bink || !m || !bpp || !dest) return o_copy(b, dest, pitch, dh, dx, dy, flags);
    w = (int)hb[0]; h = (int)hb[1];
    base = (uint8_t *)dest + (int)dy * pitch + (int)dx * bpp;
    /* put back the pixels under last frame's subtitle (Bink may not rewrite unchanged blocks) */
    if (g_saved && g_save_dst == dest) {
        for (y = 0; y < g_save_y1 - g_save_y0; y++) memcpy(base + (g_save_y0 + y) * pitch, g_save + (size_t)y * w * bpp, (size_t)w * bpp);
    }
    g_saved = 0;
    ret = o_copy(b, dest, pitch, dh, dx, dy, flags);
    ms = hb[5] ? (int)((long long)(hb[3] ? hb[3] - 1 : 0) * 1000 * hb[6] / hb[5]) : 0;
    for (k = 0; k < m->n; k++) if (ms >= m->subs[k].t0 && ms < m->subs[k].t1) break;
    if (k == m->n) k = -1;
    if (k != g_cur || !g_mask) {
        if (k != g_cur) render_sub(k, w, h);
        if (k < 0 && m->mode == M_BAND) {   /* still hide the band: area = band */
            g_save_y0 = m->y0; g_mh = m->y1 - m->y0; g_mw = w;
        }
    }
    if (m->mode == M_BAND) { g_save_y0 = m->y0; g_mh = (m->y1 > h ? h : m->y1) - m->y0; }
    if (k < 0 && m->mode != M_BAND) goto done;
    if (g_mh <= 0 || g_save_y0 + g_mh > h) goto done;
    /* save the area, then draw */
    g_save_y1 = g_save_y0 + g_mh;
    if (g_save_n < g_mh * w * bpp) { free(g_save); g_save_n = g_mh * w * bpp; g_save = (uint8_t *)malloc(g_save_n); }
    for (y = 0; y < g_mh; y++) memcpy(g_save + (size_t)y * w * bpp, base + (g_save_y0 + y) * pitch, (size_t)w * bpp);
    g_saved = 1; g_save_dst = dest;
    {
        int cr = (m->color >> 16) & 255, cg = (m->color >> 8) & 255, cb = m->color & 255;
        for (y = 0; y < g_mh; y++) {
            uint8_t *row = base + (g_save_y0 + y) * pitch;
            for (x = 0; x < w; x++) {
                uint8_t *p = row + x * bpp;
                int r, g, bl, a, e;
                if (m->mode == M_BAND) { r = g = bl = 0; }
                else {
                    get_px(p, type, &r, &g, &bl);
                    if (k >= 0 && x >= g_bx0 && x < g_bx1 && y >= g_by0 && y < g_by1) { r = r * 2 / 5; g = g * 2 / 5; bl = bl * 2 / 5; }
                }
                if (k >= 0 && g_mask) {
                    a = g_mask[y * w + x]; e = g_edge[y * w + x];
                    if (e) { r = r * (255 - e) / 255; g = g * (255 - e) / 255; bl = bl * (255 - e) / 255; }
                    if (a) { r += (cr - r) * a / 255; g += (cg - g) * a / 255; bl += (cb - bl) * a / 255; }
                }
                put_px(p, type, r, g, bl);
            }
        }
    }
done:
#ifdef KJP_TEST
    if (g_dump[0]) {
        const char *s = g_dump; int i = 0;
        while (*s) {
            int t = atoi(s);
            if (!(g_dumped & (1 << i)) && ms >= t) { g_dumped |= 1 << i; dump_frame(base, pitch, type, w, h, t); }
            while (*s && *s != ',') s++;
            if (*s == ',') s++;
            i++;
        }
    }
    {
        static int logged;
        if (!logged) { logged = 1; dlog("BinkCopyToBuffer type %u bpp %d %dx%d pitch %d dh %u at %u,%u frame %u rate %u/%u",
                                       type, bpp, w, h, pitch, dh, dx, dy, hb[3], hb[5], hb[6]); }
    }
#endif
    return ret;
}

void moviesub_init(void)
{
    o_open = (OpenFn)iat_hook("binkw32.dll", "_BinkOpen@8", (void *)h_open);
    o_copy = (CopyFn)iat_hook("binkw32.dll", "_BinkCopyToBuffer@28", (void *)h_copy);
    o_close = (CloseFn)iat_hook("binkw32.dll", "_BinkClose@4", (void *)h_close);
    if (!o_open || !o_copy || !o_close) {   /* all or nothing */
        if (o_open) iat_hook("binkw32.dll", "_BinkOpen@8", (void *)o_open);
        if (o_copy) iat_hook("binkw32.dll", "_BinkCopyToBuffer@28", (void *)o_copy);
        if (o_close) iat_hook("binkw32.dll", "_BinkClose@4", (void *)o_close);
    }
    dlog("moviesub %p %p %p", o_open, o_copy, o_close);
}
