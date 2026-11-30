/* Star Wars: Knights of the Old Republic (Steam swkotor.exe) Japanese patch - shared declarations */
#pragma once
#include <windows.h>
#include <stdint.h>

/* ---- game (swkotor.exe, image base 0x400000, SteamStub: .text is decrypted after load) ---- */
#define A_WRAP       0x45a2f0   /* CAurGUIString::Wrap(int width)   thiscall, ret 4 */
#define A_DRAW       0x45a850   /* CAurGUIString::Draw(int unused)  thiscall, ret 4 */
#define A_FTOL       0x6fae8c   /* _ftol */
#define G_SCRIDX     (*(short *)0x7b9460)
#define G_SCRW       (*(short *)(0x7b946c + G_SCRIDX * 10))
#define G_SCRH       (*(short *)(0x7b946e + G_SCRIDX * 10))

typedef struct { float x, y, z; } Vec3;
typedef struct {              /* txi font block (fontinfo) */
    int numchars;             /* +0x00 */
    float fontheight;         /* +0x04 */
    float baseline;           /* +0x08 */
    float texwidth;           /* +0x0c */
    float spacingR;           /* +0x10 */
    float spacingB;           /* +0x14 */
    Vec3 *ul; int uln, ulcap; /* +0x18 upperleftcoords */
    Vec3 *lr; int lrn, lrcap; /* +0x24 lowerrightcoords */
} FontInfo;

typedef struct { int *p; int n, cap; } IntVec;
typedef struct GStr {         /* text object (vtable 0x741878) */
    void **vt;                /* +0x00 */
    int f04;                  /* +0x04 */
    int y;                    /* +0x08 */
    int w;                    /* +0x0c box width */
    int h;                    /* +0x10 box height */
    char *text;               /* +0x14 */
    void *font;               /* +0x18 font object: vt[0x38/4]() -> FontInfo*, vt[0xb4/4]() binds */
    float r, g, b;            /* +0x1c */
    IntVec lw;                /* +0x28 line widths */
    IntVec ll;                /* +0x34 line byte lengths (<0 = hyphenated) */
    float scale;              /* +0x40 */
    short f44;
    uint8_t flags;            /* +0x46 */
} GStr;

/* ---- kjp.c ---- */
#ifdef KJP_TEST
extern int g_test;
void dlog(const char *fmt, ...);
#else
#define g_test 0
#define dlog(...) ((void)0)
#endif
extern HMODULE g_self;
void patch_jmp(uint32_t at, void *to);
void patch_bytes(uint32_t at, const void *b, int n);
void *iat_hook(const char *dll, const char *func, void *repl);
void *make_tramp(uint32_t at, int n);

#ifdef KJP_TEST
/* ---- testio.c ---- */
void testio_init(void);
void testio_swap(HDC dc);
HRESULT testio_wrap_dinput(void *di);
#endif

/* ---- render.c ---- */
void render_init(void);
void moviesub_init(void);   /* moviesub.c: Japanese movie subtitles (data: moviesub_data.h from tools/gen_moviesub.py) */
int  jp_lead(const uint8_t *s);

/* ---- text.c ---- */
void text_init(void);
HANDLE text_open_hook(const char *name, DWORD acc, DWORD share, LPSECURITY_ATTRIBUTES sa, DWORD disp, DWORD flags, HANDLE tmpl);
