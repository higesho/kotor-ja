/* KOTOR Japanese patch: entry point, patch helpers, deferred install (SteamStub decrypts .text after load) */
#include "kjp.h"
#include <stdio.h>
#include <stdarg.h>

void proxy_init(void);
HRESULT WINAPI real_DirectInput8Create(HINSTANCE h, DWORD v, REFIID r, LPVOID *o, LPUNKNOWN u);

HMODULE g_self;
#ifdef KJP_TEST
int g_test;
static FILE *g_log;
static CRITICAL_SECTION g_logcs;
void dlog(const char *fmt, ...)
{
    va_list ap;
    if (!g_log) return;
    EnterCriticalSection(&g_logcs);
    va_start(ap, fmt);
    vfprintf(g_log, fmt, ap);
    va_end(ap);
    fputc('\n', g_log);
    fflush(g_log);
    LeaveCriticalSection(&g_logcs);
}
#endif

void patch_bytes(uint32_t at, const void *b, int n)
{
    DWORD old;
    VirtualProtect((void *)at, n, PAGE_EXECUTE_READWRITE, &old);
    memcpy((void *)at, b, n);
    VirtualProtect((void *)at, n, old, &old);
    FlushInstructionCache(GetCurrentProcess(), (void *)at, n);
}

void patch_jmp(uint32_t at, void *to)
{
    uint8_t b[5];
    b[0] = 0xe9;
    *(int32_t *)(b + 1) = (int32_t)((uint32_t)to - (at + 5));
    patch_bytes(at, b, 5);
}

/* copy n prologue bytes (no relative branches in them) + jmp back */
void *make_tramp(uint32_t at, int n)
{
    uint8_t *t = (uint8_t *)VirtualAlloc(NULL, 64, MEM_COMMIT | MEM_RESERVE, PAGE_EXECUTE_READWRITE);
    memcpy(t, (void *)at, n);
    t[n] = 0xe9;
    *(int32_t *)(t + n + 1) = (int32_t)((at + n) - ((uint32_t)t + n + 5));
    return t;
}

void *iat_hook(const char *dll, const char *func, void *repl)
{
    uint8_t *base = (uint8_t *)GetModuleHandleA(NULL);
    IMAGE_NT_HEADERS *nt = (IMAGE_NT_HEADERS *)(base + ((IMAGE_DOS_HEADER *)base)->e_lfanew);
    IMAGE_DATA_DIRECTORY *dir = &nt->OptionalHeader.DataDirectory[IMAGE_DIRECTORY_ENTRY_IMPORT];
    IMAGE_IMPORT_DESCRIPTOR *imp = (IMAGE_IMPORT_DESCRIPTOR *)(base + dir->VirtualAddress);
    for (; imp->Name; imp++) {
        IMAGE_THUNK_DATA *names, *addrs;
        if (_stricmp((char *)(base + imp->Name), dll)) continue;
        names = (IMAGE_THUNK_DATA *)(base + imp->OriginalFirstThunk);
        addrs = (IMAGE_THUNK_DATA *)(base + imp->FirstThunk);
        for (; names->u1.AddressOfData; names++, addrs++) {
            IMAGE_IMPORT_BY_NAME *ibn;
            if (names->u1.Ordinal & IMAGE_ORDINAL_FLAG) continue;
            ibn = (IMAGE_IMPORT_BY_NAME *)(base + names->u1.AddressOfData);
            if (!strcmp((char *)ibn->Name, func)) {
                void *old = (void *)addrs->u1.Function;
                DWORD prot;
                VirtualProtect(&addrs->u1.Function, 4, PAGE_READWRITE, &prot);
                addrs->u1.Function = (ULONG_PTR)repl;
                VirtualProtect(&addrs->u1.Function, 4, prot, &prot);
                return old;
            }
        }
    }
    return NULL;
}

/* ---------- CreateFileA: translated dialog.tlk ---------- */
static HANDLE (WINAPI *o_CreateFileA)(LPCSTR, DWORD, DWORD, LPSECURITY_ATTRIBUTES, DWORD, DWORD, HANDLE);
static HANDLE WINAPI h_CreateFileA(LPCSTR name, DWORD acc, DWORD share, LPSECURITY_ATTRIBUTES sa, DWORD disp, DWORD flags, HANDLE tmpl)
{
    HANDLE h = text_open_hook(name, acc, share, sa, disp, flags, tmpl);
    if (h) return h;
    return o_CreateFileA(name, acc, share, sa, disp, flags, tmpl);
}

#ifdef KJP_TEST
/* ---------- test: unique window title, back-buffer capture ---------- */
static HWND (WINAPI *o_CreateWindowExA)(DWORD, LPCSTR, LPCSTR, DWORD, int, int, int, int, HWND, HMENU, HINSTANCE, LPVOID);
static HWND WINAPI h_CreateWindowExA(DWORD ex, LPCSTR cls, LPCSTR title, DWORD st, int x, int y, int w, int h, HWND p, HMENU m, HINSTANCE i, LPVOID lp)
{
    if (g_test && title && !strncmp(title, "Star Wars", 9)) title = "KOTOR JP TEST";
    return o_CreateWindowExA(ex, cls, title, st, x, y, w, h, p, m, i, lp);
}
/* the game teleports the OS cursor; in tests the user's real mouse must stay where it is */
static BOOL WINAPI h_SetCursorPos(int x, int y) { return TRUE; }
/* the game minimizes itself when it loses the foreground; tests run in the background */
static BOOL (WINAPI *o_ShowWindow)(HWND, int);
static BOOL WINAPI h_ShowWindow(HWND w, int cmd)
{
    if (cmd == SW_MINIMIZE || cmd == SW_SHOWMINIMIZED || cmd == SW_SHOWMINNOACTIVE || cmd == SW_FORCEMINIMIZE) return TRUE;
    return o_ShowWindow(w, cmd);
}
static BOOL (WINAPI *o_SwapBuffers)(HDC);
static BOOL WINAPI h_SwapBuffers(HDC dc)
{
    testio_swap(dc);
    return o_SwapBuffers(dc);
}
#endif

static int text_decrypted(void)
{
    __try {
        return *(volatile uint32_t *)A_WRAP == 0x5310ec83 && *(volatile uint32_t *)A_DRAW == 0x894cec83;
    } __except (EXCEPTION_EXECUTE_HANDLER) { return 0; }
}

static DWORD WINAPI install_thread(void *p)
{
    int i;
    for (i = 0; i < 20000 && !text_decrypted(); i++) Sleep(1);
    if (!text_decrypted()) { dlog("text not decrypted, giving up"); return 0; }
    dlog("install after %d ms", i);
    o_CreateFileA = iat_hook("KERNEL32.dll", "CreateFileA", (void *)h_CreateFileA);
#ifdef KJP_TEST
    if (g_test) {
        o_CreateWindowExA = iat_hook("USER32.dll", "CreateWindowExA", (void *)h_CreateWindowExA);
        o_SwapBuffers = iat_hook("GDI32.dll", "SwapBuffers", (void *)h_SwapBuffers);
        iat_hook("USER32.dll", "SetCursorPos", (void *)h_SetCursorPos);
        o_ShowWindow = (BOOL (WINAPI *)(HWND, int))iat_hook("USER32.dll", "ShowWindow", (void *)h_ShowWindow);
    }
#endif
    text_init();
    render_init();
    moviesub_init();
    return 0;
}

HRESULT WINAPI p_DirectInput8Create(HINSTANCE h, DWORD v, REFIID r, LPVOID *o, LPUNKNOWN u)
{
    HRESULT hr = real_DirectInput8Create(h, v, r, o, u);
#ifdef KJP_TEST
    if (g_test && SUCCEEDED(hr) && o && *o) testio_wrap_dinput(*o);
#endif
    return hr;
}

BOOL WINAPI DllMain(HINSTANCE h, DWORD reason, LPVOID r)
{
    if (reason == DLL_PROCESS_ATTACH) {
        g_self = h;
        DisableThreadLibraryCalls(h);
        proxy_init();
#ifdef KJP_TEST
        {
            char buf[MAX_PATH];
            InitializeCriticalSection(&g_logcs);
            if (GetEnvironmentVariableA("KJP_TEST", buf, sizeof buf)) g_test = 1;
            if (GetEnvironmentVariableA("KJP_LOG", buf, sizeof buf)) g_log = fopen(buf, "w");
            if (g_test) testio_init();
        }
#endif
        CloseHandle(CreateThread(NULL, 0, install_thread, NULL, 0, NULL));
    }
    return TRUE;
}
