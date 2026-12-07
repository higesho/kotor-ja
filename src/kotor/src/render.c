/* Text rendering: EUC-JP aware line wrap (replaces CAurGUIString::Wrap) and glyph loop (inside ::Draw).
   Single-byte characters keep the game's bitmap font; Japanese glyphs come from a GDI-rendered
   cache texture (BIZ UDPGothic, embedded resource) drawn in a second GL_QUADS batch per line. */
#include "kjp.h"
#include <GL/gl.h>
#include <math.h>
#include <stdlib.h>
#include <ctype.h>

#define TEXSZ 1024
#define NCODE (94 * 94)
#define GL_TEXTURE_BINDING_2D_ 0x8069

int jp_lead(const uint8_t *s) { return s[0] >= 0xa1 && s[0] <= 0xfe && s[1] >= 0xa1 && s[1] <= 0xfe; }
static int jcode(const uint8_t *s) { return (s[0] - 0xa1) * 94 + (s[1] - 0xa1); }

/* ---------- glyph cache ---------- */
typedef struct {
    int size;                 /* em = cell height in screen pixels */
    GLuint tex;
    int cell, cols, cap, used;
    uint16_t slot[NCODE];     /* slot+1, 0 = not uploaded */
    uint8_t adv[NCODE];       /* advance+1 */
    HFONT hf;
    HGLRC ctx;                /* the game draws with several GL contexts (the dialog band has its own) */
} Cache;
#define NCACHE 32
static Cache *g_cache[NCACHE];
static int g_ncache;
static HDC g_dc;
static HBITMAP g_bmp;
static uint32_t *g_bits;
static int g_bmpsz;
static uint8_t *g_up;

static void gdi_init(void)
{
    HRSRC r;
    if (g_dc) return;
    r = FindResourceA(g_self, MAKEINTRESOURCEA(2), "KJP");
    if (r) {
        DWORD n = 0;
        HGLOBAL g = LoadResource(g_self, r);
        AddFontMemResourceEx(LockResource(g), SizeofResource(g_self, r), NULL, &n);
    }
    g_dc = CreateCompatibleDC(NULL);
    SetBkMode(g_dc, TRANSPARENT);
    SetTextColor(g_dc, RGB(255, 255, 255));
    SetTextAlign(g_dc, TA_TOP | TA_LEFT);
}

/* contexts whose texture names are shared (wglShareLists): ctx -> representative */
static HGLRC g_shr_ctx[64], g_shr_rep[64];
static int g_nshr;
static HGLRC ctx_rep(HGLRC rc)
{
    int i;
    for (i = 0; i < g_nshr; i++) if (g_shr_ctx[i] == rc) return g_shr_rep[i];
    return rc;
}
static void shr_forget(HGLRC rc)
{
    int i;
    for (i = 0; i < g_nshr; i++)
        if (g_shr_ctx[i] == rc) { g_shr_ctx[i] = g_shr_ctx[--g_nshr]; g_shr_rep[i] = g_shr_rep[g_nshr]; i--; }
}
/* forget a cache's texture (its name no longer means our atlas); the font and advances stay */
static void cache_drop(Cache *c)
{
    memset(c->slot, 0, sizeof c->slot);
    c->used = 0;
    c->tex = 0;
    c->ctx = NULL;
}

/* ctx: GL context whose texture names the cache uses (NULL = metrics only, any context) */
static Cache *cache_get(int size, HGLRC ctx)
{
    int i;
    Cache *c;
    if (size < 6) size = 6;
    if (size > 96) size = 96;
    for (i = 0; i < g_ncache; i++)
        if (g_cache[i]->size == size && (!ctx || g_cache[i]->ctx == ctx || !g_cache[i]->ctx)) {
            c = g_cache[i];
            if (ctx && !c->ctx) c->ctx = ctx;
            return c;
        }
    gdi_init();
    if (g_ncache == NCACHE) i = NCACHE - 1;
    else i = g_ncache++;
    c = g_cache[i];
    if (!c) c = g_cache[i] = (Cache *)calloc(1, sizeof(Cache));
    else {
        if (c->tex && c->ctx && c->ctx == wglGetCurrentContext()) glDeleteTextures(1, &c->tex);
        if (c->hf) DeleteObject(c->hf);
        memset(c, 0, sizeof *c);
    }
    c->size = size;
    c->ctx = ctx;
    c->cell = size + 2;
    c->cols = TEXSZ / c->cell;
    c->cap = c->cols * c->cols;
    c->hf = CreateFontW(-size, 0, 0, 0, size <= 14 ? FW_BOLD : FW_NORMAL, 0, 0, 0, DEFAULT_CHARSET,
                        OUT_TT_ONLY_PRECIS, CLIP_DEFAULT_PRECIS, ANTIALIASED_QUALITY, DEFAULT_PITCH, L"BIZ UDPGothic");
    return c;
}
static Cache *cache_for(int size) { return cache_get(size, NULL); }

static WCHAR euc2w(int code)
{
    char b[2];
    WCHAR w = 0x3013;
    b[0] = (char)(0xa1 + code / 94);
    b[1] = (char)(0xa1 + code % 94);
    if (!MultiByteToWideChar(20932, MB_ERR_INVALID_CHARS, b, 2, &w, 1)) w = 0x3013;
    return w;
}

static int glyph_adv(Cache *c, int code)
{
    if (!c->adv[code]) {
        WCHAR w = euc2w(code);
        SIZE sz;
        int a;
        gdi_init();
        SelectObject(g_dc, c->hf);
        if (!GetTextExtentPoint32W(g_dc, &w, 1, &sz)) sz.cx = c->size;
        a = sz.cx;
        if (a < 1) a = 1;
        if (a > 254) a = 254;
        c->adv[code] = (uint8_t)(a + 1);
    }
    return c->adv[code] - 1;
}

/* returns slot, uploads the glyph if needed; *reset set when the cache was flushed */
static int glyph_slot(Cache *c, int code, int *reset)
{
    int s, x, y, sx, sy, cell = c->cell;
    WCHAR w;
    if (c->slot[code]) return c->slot[code] - 1;
    if (!c->tex) {
        uint32_t *z = (uint32_t *)malloc(TEXSZ * TEXSZ * 4);
        int k;
        for (k = 0; k < TEXSZ * TEXSZ; k++) z[k] = 0x00ffffff;   /* white, transparent: no dark fringes */
        {   /* our own name range, far above the names the game uses; skip any that exist */
            static GLuint next = 0x7f000000u;
            while (glIsTexture(next)) next++;
            c->tex = next++;
            dlog("glyph tex %x size %d ctx %p", c->tex, c->size, (void *)c->ctx);
        }
        glBindTexture(GL_TEXTURE_2D, c->tex);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP);
        glPixelStorei(GL_UNPACK_ALIGNMENT, 1);
        glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, TEXSZ, TEXSZ, 0, GL_RGBA, GL_UNSIGNED_BYTE, z);
        free(z);
    }
    if (c->used >= c->cap) {
        memset(c->slot, 0, sizeof c->slot);
        c->used = 0;
        if (reset) *reset = 1;
    }
    s = c->used++;
    c->slot[code] = (uint16_t)(s + 1);
    /* rasterize */
    if (g_bmpsz < cell) {
        BITMAPINFO bi = { 0 };
        if (g_bmp) DeleteObject(g_bmp);
        bi.bmiHeader.biSize = sizeof bi.bmiHeader;
        bi.bmiHeader.biWidth = 100;
        bi.bmiHeader.biHeight = -100;
        bi.bmiHeader.biPlanes = 1;
        bi.bmiHeader.biBitCount = 32;
        g_bmp = CreateDIBSection(g_dc, &bi, DIB_RGB_COLORS, (void **)&g_bits, NULL, 0);
        SelectObject(g_dc, g_bmp);
        g_bmpsz = 100;
        g_up = (uint8_t *)malloc(100 * 100 * 4);
    }
    memset(g_bits, 0, 100 * 100 * 4);
    SelectObject(g_dc, c->hf);
    w = euc2w(code);
    TextOutW(g_dc, 1, 1, &w, 1);
    GdiFlush();
    for (y = 0; y < cell; y++)
        for (x = 0; x < cell; x++) {
            uint32_t p = g_bits[y * 100 + x];
            int v = (p >> 8) & 255;
            uint8_t *o = g_up + (y * cell + x) * 4;
            o[0] = o[1] = o[2] = 255; o[3] = (uint8_t)v;
        }
    sx = (s % c->cols) * cell;
    sy = (s / c->cols) * cell;
    glBindTexture(GL_TEXTURE_2D, c->tex);
    glPixelStorei(GL_UNPACK_ALIGNMENT, 1);
    glTexSubImage2D(GL_TEXTURE_2D, 0, sx, sy, cell, cell, GL_RGBA, GL_UNSIGNED_BYTE, g_up);
    return s;
}

/* Japanese em: the font's line height includes leading, and the Latin glyphs fill only part of it,
   so a full-height kanji looks too big and touches the next line in packed lists */
#define JP_EM 0.82f
static int size_of(GStr *s, FontInfo *fi)
{
    return (int)floor(fi->fontheight * s->scale * 100.0f * JP_EM + 0.5f);
}

static FontInfo *font_info(GStr *s)
{
    return ((FontInfo *(__fastcall *)(void *))((void **)*(void ***)s->font)[0x38 / 4])(s->font);
}

/* ---------- Wrap (replaces 0x45a2f0) ---------- */
typedef void (__fastcall *GrowFn)(IntVec *v, void *edx, int cap);
static void vpush(IntVec *v, int x)
{
    if (v->n == v->cap) ((GrowFn)0x5e03c0)(v, NULL, v->cap ? v->cap * 2 : 8);
    v->p[v->n++] = x;
}

/* kinsoku: characters that must not start a line / end a line (EUC-JP) */
static const char *NOSTART = "、。，．・：；？！ー）」』】〕｝〉》ぁぃぅぇぉっゃゅょゎァィゥェォッャュョヮヵヶ…‥～";
static const char *NOEND = "（「『【〔｛〈《";
static uint8_t g_nostart[NCODE], g_noend[NCODE];
static void kinsoku_init(void)
{
    static int done;
    WCHAR w[128];
    char e[8];
    int i, n;
    if (done) return;
    done = 1;
    n = MultiByteToWideChar(CP_UTF8, 0, NOSTART, -1, w, 128);
    for (i = 0; i < n - 1; i++)
        if (WideCharToMultiByte(20932, 0, w + i, 1, e, 8, NULL, NULL) == 2) g_nostart[jcode((uint8_t *)e)] = 1;
    n = MultiByteToWideChar(CP_UTF8, 0, NOEND, -1, w, 128);
    for (i = 0; i < n - 1; i++)
        if (WideCharToMultiByte(20932, 0, w + i, 1, e, 8, NULL, NULL) == 2) g_noend[jcode((uint8_t *)e)] = 1;
}

static int sb_width(FontInfo *fi, GStr *s, int c)
{
    float f = ((fi->lr[c].x - fi->ul[c].x) * fi->texwidth + fi->spacingR) * s->scale * 100.0f + 0.25f;
    return (int)f;
}

static void __fastcall h_wrap(GStr *s, void *edx, int width)
{
    FontInfo *fi;
    Cache *c;
    const uint8_t *p, *q;
    int maxw, len, ow;
    if (s->f04 == 0 && s->w == 0) return;
    fi = font_info(s);
    s->lw.n = 0;
    s->ll.n = 0;
    p = (const uint8_t *)s->text;
    if (!p || !*p) return;
    kinsoku_init();
    maxw = width == -1 ? (short)s->w : width;
    len = (int)strlen((const char *)p);
    ow = (int)(((fi->lr['o'].x + fi->spacingR - fi->ul['o'].x) * s->scale * fi->texwidth * 100.0f));
    if (len == 1 && maxw < ow) return;
    if (len <= 2 && maxw < 2 * ow) return;
    c = cache_for(size_of(s, fi));
    while (*p) {
        const uint8_t *brk = NULL, *next = NULL;
        int wbrk = 0, w = 0, prevjp = 0, prevcode = -1;
        if (*p == '\n') { vpush(&s->lw, 0); vpush(&s->ll, 0); p++; continue; }
        q = p;
        for (;;) {
            int cw, clen, jp, code;
            if (!*q || *q == '\n') {
                vpush(&s->lw, w);
                vpush(&s->ll, (int)(q - p));
                p = *q ? q + 1 : q;
                break;
            }
            jp = jp_lead(q);
            code = jp ? jcode(q) : -1;
            if (q > p) {   /* break opportunity before q */
                if (*q == ' ') { brk = q; next = q + 1; wbrk = w; }
                else if ((jp || prevjp) && q[-1] != ' ' && !(jp && g_nostart[code]) && !(prevjp && g_noend[prevcode])) {
                    brk = q; next = q; wbrk = w;
                } else if (q[-1] == '-' && q - 1 > p && isalpha(q[-2]) && isalpha(*q)) {
                    brk = q; next = q; wbrk = w;
                }
            }
            if (jp) { cw = glyph_adv(c, code); clen = 2; }
            else { cw = sb_width(fi, s, *q); clen = 1; }
            if (q > p && *q != ' ' && w + cw > maxw) {
                if (!brk) { brk = q; next = q; wbrk = w; }
                vpush(&s->lw, wbrk);
                vpush(&s->ll, (int)(brk - p));
                p = next;
                break;
            }
            w += cw;
            prevjp = jp; prevcode = code;
            q += clen;
        }
    }
}

/* ---------- glyph loop (inside Draw, 0x45adbc .. 0x45afc6) ---------- */
typedef struct { float x; int code; } JPos;
static JPos g_jp[512];

/* regs: pushad block (regs[0]=edi, regs[1]=esi(FontInfo*)), F = Draw's esp at the loop */
const uint8_t *__cdecl line_draw(uint32_t *regs)
{
    uint8_t *F = (uint8_t *)(regs + 8);
    GStr *s = *(GStr **)(F + 0x14);
    FontInfo *fi = (FontInfo *)regs[1];
    const uint8_t *p = (const uint8_t *)regs[0];
    int count = *(int *)(F + 0x34), i, nj = 0, sw = G_SCRW, sh = G_SCRH;
    float x = *(float *)(F + 0x1c), y = *(float *)(F + 0x18);
    float xs = *(float *)(F + 0x44);
    uint32_t col = *(uint32_t *)(F + 0x4c), white = *(uint32_t *)(F + 0x54);
    float hpx = fi->fontheight * s->scale * 100.0f;
    float ytop = 1.0f - y, ybot = 1.0f - (y + hpx / sh);
    const float k = 9.999999747378752e-05f;
    float sp = fi->spacingR * s->scale * 100.0f / sw;
    Cache *c = cache_get(size_of(s, fi), wglGetCurrentContext());

    for (i = 0; i < count; ) {
        if (i + 1 < count && jp_lead(p + i)) {
            int code = jcode(p + i);
            if (nj < 512) { g_jp[nj].x = x; g_jp[nj].code = code; nj++; }
            x += (float)glyph_adv(c, code) / sw;
            i += 2;
            continue;
        } else {
            int ch = p[i];
            Vec3 *u = &fi->ul[ch], *l = &fi->lr[ch];
            float x2 = x + (l->x - u->x) * xs;
            glColor4ubv((GLubyte *)(ch < 0x20 ? &white : &col));
            glTexCoord2f(u->x - k, u->y - k); glVertex4f(x, ytop, 0, 1);
            glTexCoord2f(u->x - k, l->y - k); glVertex4f(x, ybot, 0, 1);
            glTexCoord2f(l->x - k, l->y - k); glVertex4f(x2, ybot, 0, 1);
            glTexCoord2f(l->x - k, u->y - k); glVertex4f(x2, ytop, 0, 1);
            x += (sp + l->x - u->x) * xs;
            i++;
        }
    }
    if (nj) {
        GLint old = 0;
        int reset = 0, j, pass, cell = c->cell;
        float qw = (float)cell / sw, qh = (float)cell / sh, t = (float)cell / TEXSZ;
        glEnd();
        glGetIntegerv(GL_TEXTURE_BINDING_2D_, &old);
#ifdef KJP_TEST
        {
            static int nlog;
            static unsigned seenh[256]; unsigned hh = 2166136261u; const char *tp; int si;
            for (tp = s->text; tp && *tp; tp++) hh = (hh ^ (uint8_t)*tp) * 16777619u;
            for (si = 0; si < nlog && seenh[si] != hh; si++) ;
            if (si == nlog && nlog < 256) {
                seenh[nlog] = hh;
                GLint at = 0, env = 0, mm = 0, af = 0, bs = 0, bd = 0;
                GLfloat aref = 0, tm[16];
                GLint minf = 0, maxl = 0, tgen = 0, cm = 0;
                nlog++;
                glGetTexParameteriv(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, &minf);
                glGetIntegerv(GL_UNPACK_ROW_LENGTH, &cm); glGetIntegerv(GL_UNPACK_SKIP_PIXELS, &maxl); glGetIntegerv(GL_UNPACK_ALIGNMENT, &tgen);
                glGetIntegerv(0x84E0, &at);
                glGetTexEnviv(GL_TEXTURE_ENV, GL_TEXTURE_ENV_MODE, &env);
                glGetIntegerv(GL_MATRIX_MODE, &mm);
                glGetIntegerv(GL_ALPHA_TEST_FUNC, &af);
                glGetFloatv(GL_ALPHA_TEST_REF, &aref);
                glGetIntegerv(GL_BLEND_SRC, &bs); glGetIntegerv(GL_BLEND_DST, &bd);
                glGetFloatv(GL_TEXTURE_MATRIX, tm);
                dlog("JP ctx=%p size=%d cell=%d x=%.4f yt=%.4f sw=%d sh=%d col=%08x tex=%d old=%d act=%x env=%x tex2d=%d blend=%d %x/%x atest=%d %x %.2f depth=%d stencil=%d scissor=%d tm0=%.2f tm5=%.2f tm12=%.2f minf=%x rowlen=%d skip=%d align=%d [%.30s]",
                     (void *)c->ctx, c->size, c->cell, g_jp[0].x, ytop, sw, sh, col, c->tex, old, at, env, glIsEnabled(GL_TEXTURE_2D), glIsEnabled(GL_BLEND), bs, bd,
                     glIsEnabled(GL_ALPHA_TEST), af, aref, glIsEnabled(GL_DEPTH_TEST), glIsEnabled(GL_STENCIL_TEST), glIsEnabled(GL_SCISSOR_TEST), tm[0], tm[5], tm[12], minf, cm, maxl, tgen, s->text);
            }
        }
#endif
#ifdef KJP_TEST
        {   /* test: KJP_SIMLOSS=1 overwrites the atlas with a small foreign texture now and then, as the game might */
            static int sim = -1, cnt;
            if (sim < 0) { char e[8]; sim = GetEnvironmentVariableA("KJP_SIMLOSS", e, sizeof e) ? 1 : 0; }
            if (sim && c->tex && ++cnt % 200 == 0) {
                static uint32_t junk[64 * 64];
                int q; for (q = 0; q < 64 * 64; q++) junk[q] = 0xff00ff00u ^ (q * 2654435761u);
                glBindTexture(GL_TEXTURE_2D, c->tex);
                glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, 64, 64, 0, GL_RGBA, GL_UNSIGNED_BYTE, junk);
                dlog("SIMLOSS overwrote tex %x", c->tex);
            }
        }
#endif
        if (c->tex) {
            GLint tw = 0;
            glBindTexture(GL_TEXTURE_2D, c->tex);
            glGetTexLevelParameteriv(GL_TEXTURE_2D, 0, GL_TEXTURE_WIDTH, &tw);
            if (!glIsTexture(c->tex) || tw != TEXSZ) {
                HGLRC cx = c->ctx;
                dlog("glyph tex %x lost (width %d), rebuilding", c->tex, tw);
                if (c->tex >= 0x7f000000u) glDeleteTextures(1, &c->tex);   /* our name: free it */
                cache_drop(c);
                c->ctx = cx;
            }
        }
        for (pass = 0; pass < 2; pass++) {
            reset = 0;
            for (j = 0; j < nj; j++) glyph_slot(c, g_jp[j].code, &reset);
            if (!reset) break;
        }
        glBindTexture(GL_TEXTURE_2D, c->tex);
        glBegin(GL_QUADS);
        glColor4ubv((GLubyte *)&col);
        for (j = 0; j < nj; j++) {
            int sl = c->slot[g_jp[j].code] - 1;
            float u0 = (float)((sl % c->cols) * cell) / TEXSZ, v0 = (float)((sl / c->cols) * cell) / TEXSZ;
            float x0 = g_jp[j].x - 1.0f / sw, y0 = ytop + (1.0f - floorf((hpx - c->size) * 0.5f)) / sh;
            glTexCoord2f(u0, v0);         glVertex4f(x0, y0, 0, 1);
            glTexCoord2f(u0, v0 + t);     glVertex4f(x0, y0 - qh, 0, 1);
            glTexCoord2f(u0 + t, v0 + t); glVertex4f(x0 + qw, y0 - qh, 0, 1);
            glTexCoord2f(u0 + t, v0);     glVertex4f(x0 + qw, y0, 0, 1);
        }
        glEnd();
        glBindTexture(GL_TEXTURE_2D, (GLuint)old);
        glBegin(GL_QUADS);
    }
    *(float *)(F + 0x1c) = x;
    return p + count;
}

static __declspec(naked) void line_stub(void)
{
    __asm {
        pushad
        push esp
        call line_draw
        add esp, 4
        mov [esp], eax          ; new edi
        popad
        mov ecx, [esp + 0x4c]
        mov eax, 0x45afca
        jmp eax
    }
}

/* a deleted context takes its texture names with it */
static BOOL (WINAPI *o_wglDeleteContext)(HGLRC);
static BOOL WINAPI h_wglDeleteContext(HGLRC rc)
{
    int i;
    dlog("wglDeleteContext %p", (void *)rc);
    for (i = 0; i < g_ncache; i++) if (g_cache[i]->ctx == rc) cache_drop(g_cache[i]);
    shr_forget(rc);
    return o_wglDeleteContext(rc);
}
#ifdef KJP_TEST
/* test: does the game itself use one of our atlas texture names? */
static int ours(GLuint t) { int i; for (i = 0; i < g_ncache; i++) if (t && g_cache[i]->tex == t) return 1; return 0; }
static void (WINAPI *o_glBindTexture)(GLenum, GLuint);
static void WINAPI h_glBindTexture(GLenum tg, GLuint t)
{
    static int n;
    if (ours(t) && n < 50) { n++; dlog("GAME binds our glyph tex %u (ctx %p)", t, (void *)wglGetCurrentContext()); }
    o_glBindTexture(tg, t);
}
static void (WINAPI *o_glDeleteTextures)(GLsizei, const GLuint *);
static void WINAPI h_glDeleteTextures(GLsizei n, const GLuint *t)
{
    static int k;
    GLsizei i;
    for (i = 0; i < n; i++) if (ours(t[i]) && k < 50) { k++; dlog("GAME deletes our glyph tex %u", t[i]); }
    o_glDeleteTextures(n, t);
}
#endif
/* a new context may get the handle of one deleted behind our back: nothing cached for it is valid */
static HGLRC (WINAPI *o_wglCreateContext)(HDC);
static HGLRC WINAPI h_wglCreateContext(HDC dc)
{
    int i;
    HGLRC rc = o_wglCreateContext(dc);
    dlog("wglCreateContext -> %p", (void *)rc);
    if (rc) {
        for (i = 0; i < g_ncache; i++) if (g_cache[i]->ctx == rc) cache_drop(g_cache[i]);
        shr_forget(rc);
    }
    return rc;
}
/* after wglShareLists(a, b), b's texture names are a's: what we made in b is gone */
static BOOL (WINAPI *o_wglShareLists)(HGLRC, HGLRC);
static BOOL WINAPI h_wglShareLists(HGLRC a, HGLRC b)
{
    int i;
    BOOL r = o_wglShareLists(a, b);
    dlog("wglShareLists %p %p -> %d", (void *)a, (void *)b, r);
    if (r) {
        for (i = 0; i < g_ncache; i++) if (g_cache[i]->ctx == b) cache_drop(g_cache[i]);
        shr_forget(b);
        if (g_nshr < 64) { g_shr_ctx[g_nshr] = b; g_shr_rep[g_nshr] = ctx_rep(a); g_nshr++; }
    }
    return r;
}

void render_init(void)
{
    o_wglDeleteContext = (BOOL (WINAPI *)(HGLRC))iat_hook("OPENGL32.dll", "wglDeleteContext", (void *)h_wglDeleteContext);
    o_wglCreateContext = (HGLRC (WINAPI *)(HDC))iat_hook("OPENGL32.dll", "wglCreateContext", (void *)h_wglCreateContext);
    o_wglShareLists = (BOOL (WINAPI *)(HGLRC, HGLRC))iat_hook("OPENGL32.dll", "wglShareLists", (void *)h_wglShareLists);
#ifdef KJP_TEST
    o_glBindTexture = (void (WINAPI *)(GLenum, GLuint))iat_hook("OPENGL32.dll", "glBindTexture", (void *)h_glBindTexture);
    o_glDeleteTextures = (void (WINAPI *)(GLsizei, const GLuint *))iat_hook("OPENGL32.dll", "glDeleteTextures", (void *)h_glDeleteTextures);
#endif
    patch_jmp(A_WRAP, (void *)h_wrap);
    patch_jmp(0x45adbc, (void *)line_stub);
}
