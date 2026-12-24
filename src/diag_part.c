// ==== error recorder (2026-12-19): memory dump on a crash, F9 / select+start marks, state, player 2's orders, kill boxes near player 2 ====
#include <dbghelp.h>
typedef BOOL(WINAPI *MDWD)(HANDLE, DWORD, HANDLE, MINIDUMP_TYPE, PMINIDUMP_EXCEPTION_INFORMATION, PMINIDUMP_USER_STREAM_INFORMATION, PMINIDUMP_CALLBACK_INFORMATION);
#ifdef FF_PLAYER
#define FIRST_DUMP MiniDumpNormal
#else
#define FIRST_DUMP (MINIDUMP_TYPE)(MiniDumpWithFullMemory | MiniDumpWithThreadInfo)
#endif
static MDWD g_mdwd; static wchar_t g_dumpdir[MAX_PATH]; static volatile LONG g_dumps;
static void diag_init(void) {              // loaded early: LoadLibrary inside a crash could hang
    static int done; HMODULE m; wchar_t *p; if (done) return; done = 1;
    wcscpy_s(g_dumpdir, MAX_PATH, g_cmdpath); p = wcsrchr(g_dumpdir, L'\\'); if (p) *p = 0; wcscat_s(g_dumpdir, MAX_PATH, L"\\crash"); CreateDirectoryW(g_dumpdir, NULL);
    m = LoadLibraryW(L"dbghelp.dll"); g_mdwd = m ? (MDWD)GetProcAddress(m, "MiniDumpWriteDump") : NULL; logf("recorder: dumps %s", g_mdwd ? "ready" : "NOT available");
}
static void write_dump(EXCEPTION_POINTERS *e) {   // the first one holds all memory, the next two only the stacks
    wchar_t f[MAX_PATH]; SYSTEMTIME t; HANDLE h; MINIDUMP_EXCEPTION_INFORMATION x; LONG n = InterlockedIncrement(&g_dumps); BOOL ok; if (n > 3 || !g_mdwd) return;
    GetLocalTime(&t); swprintf_s(f, MAX_PATH, L"%s\\ff_%02d%02d_%02d%02d%02d_%ld.dmp", g_dumpdir, t.wMonth, t.wDay, t.wHour, t.wMinute, t.wSecond, n);
    h = CreateFileW(f, GENERIC_WRITE, 0, NULL, CREATE_ALWAYS, 0, NULL); if (h == INVALID_HANDLE_VALUE) return;
    x.ThreadId = GetCurrentThreadId(); x.ExceptionPointers = e; x.ClientPointers = FALSE;
    ok = g_mdwd(GetCurrentProcess(), GetCurrentProcessId(), h, n == 1 ? FIRST_DUMP : MiniDumpNormal, &x, NULL, NULL); CloseHandle(h); logf("recorder: dump %ls %s", f, ok ? "written" : "FAILED");
}
static void diag_recruits(const char *why) {
    int p; DWORD o, i, n, a; char b[400]; int k;
    for (p = 1; p <= 2; p++) {
        if (!(o = hud_of(p))) continue; n = R(o + 0x1fae); k = sprintf_s(b, sizeof b, "%s: P%d leads %lu of %lu:", why, p, n, R(o + 0x1fba));
        for (i = 0; i < n && i < 12; i++) { a = obj_of(R(o + 0x1dae + 4 * i)); if (a) k += sprintf_s(b + k, sizeof b - k, " %lx(order %lu leader %s)", R(o + 0x1dae + 4 * i), R(a + 0x77f), R(a + 0x92e) == hero_of(1) ? "P1" : R(a + 0x92e) == hero_of(2) ? "P2" : "-"); }
        logf("%s", b);
    }
}
static void diag_state(const char *why) {
    char sc[96]; float m[9], a[3] = {0}, b[3] = {0}; DWORD h1 = hero_of(1), h2 = hero_of(2), e = R(VA_G_ENGINE); if (!h1) return; scene_name(sc); getpos(h1, m, a); if (h2) getpos(h2, m, b);
    logf("%s: %s speed %.2f P1 %.0f %.0f %.0f hp %.0f P2 %.0f %.0f %.0f hp %.0f", why, sc, RF(e + 0x1b40), a[0], a[1], a[2], RF(h1 + 0x7ff), b[0], b[1], b[2], h2 ? RF(h2 + 0x7ff) : 0.0f);
}
static int g_mark; static DWORD g_ordat;
static void diag_mark(const char *who) {
#ifdef FF_PLAYER
    (void)who; if (g_mark >= 0) return;
#endif
    logf("MARK %d by %s", ++g_mark, who); diag_state("mark state"); if (hero_of(1) && hero_of(2)) { diag_recruits("mark recruits"); show_items(); show_hands(); if (in_level("C02B")) snipers_cmd(); } }
static void diag_tick(void) {              // every 100 ms, main thread
    typedef SHORT(WINAPI *GAK)(int); static GAK f; static int w9, wp; static WORD wo; static DWORD last; int now; PADST st; DWORD n = GetTickCount();
    diag_init(); if (!f) f = (GAK)GetProcAddress(GetModuleHandleW(L"user32.dll"), "GetAsyncKeyState");
    now = !deaf() && in_front() && f && (f(0x78) & 0x8000) != 0; if (now && !w9) diag_mark("F9"); w9 = now;
    memset(&st, 0, sizeof st); if (hero_of(2)) p2_read(&st);
    { PADST s1; int m1 = on_pad(1) && pl_read(1, &s1) && (s1.btn & 0x30) == 0x30; static int wm; if (m1 && !wm) diag_mark("pad 1"); wm = m1; }
    now = (st.btn & 0x30) == 0x30; if (now && !wp) diag_mark("pad 2"); wp = now;
    { WORD raw = st.btn & 0xf; if (raw) one_dpad(0, &st); if ((st.btn & 7) && !(wo & 7) && !g_menuopen) { logf("ORDER by player 2: %s (cross %x)", st.btn & 1 ? "attack" : st.btn & 2 ? "defend" : "follow", raw); diag_recruits("before"); g_ordat = (n + 1500) | 1; } } wo = st.btn;
    if (g_ordat && (int)(n - g_ordat) > 0) { g_ordat = 0; diag_recruits("after 1.5 s"); }
    if (n - last > 5000) { last = n; diag_state("state"); }
}
static void diag_killbox(DWORD k) {        // any kill box that comes within 700 of player 2
    static DWORD last; DWORD g, h = hero_of(2), n = GetTickCount(); float m[9], q[3] = {0}, b[3] = {0}, d; char nm[32] = {0}; if (!h || n - last < 1000 || !(g = obj_of(R(k + 0x4e)))) return;
    getpos(g, m, q); getpos(h, m, b); d = (float)sqrt((q[0]-b[0])*(q[0]-b[0]) + (q[1]-b[1])*(q[1]-b[1]) + (q[2]-b[2])*(q[2]-b[2])); if (d > 700.0f) return; last = n; if (R(g + 4)) rdmem(R(g + 4), nm, 31);
    logf("killbox near P2: %08lx '%s' dist %.0f hero mode %lu on %lu hero(+83) %08lx (P1 %08lx) P2 hp %.0f", k, nm, d, R(k + 0x87) & 0xff, R(k + 0x82) & 0xff, R(k + 0x83), hero_of(1), RF(h + 0x7ff));
}
