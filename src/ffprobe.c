// ffprobe: eax.dll proxy for the Freedom Fighters TEST COPY only (x86, MSVC).
//
// What it does, in order, inside DllMain (before Freedom.Exe's entry point runs):
//   1. refuses to run from a Steam library folder (path contains "\steamapps\")
//   2. SHA-256 of the running Freedom.Exe file must equal EXPECTED_SHA256, else terminate
//   3. in-memory spot checks of the addresses this probe uses, else terminate
//   4. creates <exe dir>\userdata\IO Interactive\Freedom Fighters and checks it (exists, short path ok)
//   5. patches Freedom.Exe's IAT slot for SHELL32!SHGetKnownFolderPath (in memory only) so
//      FOLDERID_RoamingAppData resolves to <exe dir>\userdata; verifies the patch, else terminate
//   6. starts a read-only probe thread that logs the hero table, hero index/camera fields and the
//      ZGeomBuffer instance (all reads guarded by __try/__except)
// All 7 exports of the original eax.dll are forwarded to eax_orig.dll (same names and ordinals).
// No game memory is written except the one IAT slot in step 5.
#include <windows.h>
#include <shlobj.h>
#include <knownfolders.h>
#include <stdarg.h>
#include <stdio.h>
#include <string.h>

// ---- forwarders: original eax.dll exports (ordinals 1..7), Freedom.Exe imports only #6 ----
#pragma comment(linker, "/export:DllCanUnloadNow=eax_orig.DllCanUnloadNow,@1,PRIVATE")
#pragma comment(linker, "/export:DllGetClassObject=eax_orig.DllGetClassObject,@2,PRIVATE")
#pragma comment(linker, "/export:DllRegisterServer=eax_orig.DllRegisterServer,@3,PRIVATE")
#pragma comment(linker, "/export:DllUnregisterServer=eax_orig.DllUnregisterServer,@4,PRIVATE")
#pragma comment(linker, "/export:EAXDirectSoundCreate=eax_orig.EAXDirectSoundCreate,@5")
#pragma comment(linker, "/export:EAXDirectSoundCreate8=eax_orig.EAXDirectSoundCreate8,@6")
#pragma comment(linker, "/export:GetCurrentVersion=eax_orig.GetCurrentVersion,@7")

#define EXPECTED_SHA256 "b05ca73c44474320e1b7321c24be66270f1de2a0686b063b6cb18e9ed21de9c9"

// The exe is DYNAMIC_BASE: addresses below are for image base 0x00400000, rebased by g_delta.
static DWORD g_delta;

// Freedom.Exe (Steam buildid 6153020) addresses, all from local Ghidra/byte analysis
#define VA_IAT_SHGKFP      (0x0067617Cu + g_delta)  // IAT slot SHELL32!SHGetKnownFolderPath
#define VA_STR_MAINCAM2    (0x006AC8A8u + g_delta)  // "MainCamera2"
#define VA_STR_HITMANGR2   (0x0068FCBCu + g_delta)  // "HitmanGround2"
#define VA_VT_ZFFHERO      (0x006AC060u + g_delta)  // ZFFHERO::vftable
#define VA_FN_HEROINIT     (0x0058E720u + g_delta)  // ZFFHERO vtable slot 85 (+0x154)
#define VA_VT_GEOMBUFFER   (0x0068E2E4u + g_delta)  // ZGeomBuffer::vftable
#define VA_FN_CREATEGEOM   (0x00495F10u + g_delta)  // ZGeomBuffer vtable slot 1
#define VA_G_ENGINE        (0x0070039Cu + g_delta)  // engine object pointer
#define VA_G_FFGAME        (0x007003B8u + g_delta)  // game object pointer (hero table at +0x2c39)
#define VA_DATA_START      (0x006E4000u + g_delta)  // .data
#define VA_DATA_SIZE       1245772u
#define OFF_HERO_TABLE     0x2C39u
#define OFF_HERO_INDEX     0x684u
#define OFF_HERO_CAMERA    0x676u
#define OFF_ENGINE_MPFLAG  0x1B5Du

static HANDLE g_log = INVALID_HANDLE_VALUE;
#if defined FF_RELEASE && !defined FF_TESTHOOK
#define FF_PLAYER 1
#endif
#ifdef FF_PLAYER
#define LOGNAME L"splitscreen.log"
#else
#define LOGNAME L"ffprobe.log"
#endif
extern const char g_modmark[]; const char g_modmark[] = "FF-SPLITSCREEN-MOD";   // the setup program knows our file by this
static wchar_t g_userdata[MAX_PATH];

// ---- logging (Win32 only, timestamped) ---------------------------------------------------
static void logf(const char *fmt, ...) {
    char buf[1536]; int n; DWORD w; SYSTEMTIME t; va_list ap;
    if (g_log == INVALID_HANDLE_VALUE) return;
    GetLocalTime(&t);
    n = _snprintf_s(buf, sizeof buf, _TRUNCATE, "%04d-%02d-%02d %02d:%02d:%02d.%03d [%lu] ",
                    t.wYear, t.wMonth, t.wDay, t.wHour, t.wMinute, t.wSecond, t.wMilliseconds,
                    GetCurrentThreadId());
    if (n < 0) n = 0;
    va_start(ap, fmt);
    { int m = _vsnprintf_s(buf + n, sizeof buf - n - 2, _TRUNCATE, fmt, ap); n = m < 0 ? (int)strlen(buf) : n + m; }
    va_end(ap);
    buf[n++] = '\r'; buf[n++] = '\n';
#ifdef FF_PLAYER
    { static volatile LONG total; if (InterlockedExchangeAdd(&total, n) > 8 * 1024 * 1024) return; }
#endif
    WriteFile(g_log, buf, (DWORD)n, &w, NULL);
}

static void die(const char *why) {
    logf("FATAL: %s -> terminating game process to protect saves/memory", why);
    if (g_log != INVALID_HANDLE_VALUE) FlushFileBuffers(g_log);
    TerminateProcess(GetCurrentProcess(), 0xFF);
}

// ---- guarded reads -----------------------------------------------------------------------
static int rd32(DWORD addr, DWORD *out) {
    if (addr < 0x10000u) return 0;
    __try { *out = *(volatile DWORD *)addr; return 1; }
    __except (EXCEPTION_EXECUTE_HANDLER) { return 0; }
}
static int rdmem(DWORD addr, void *dst, size_t n) {
    if (addr < 0x10000u) return 0;
    __try { memcpy(dst, (const void *)addr, n); return 1; }
    __except (EXCEPTION_EXECUTE_HANDLER) { return 0; }
}

// ---- SHA-256 (FIPS 180-4), no external dependencies ----------------------------------------
typedef struct { DWORD s[8]; unsigned __int64 len; unsigned char b[64]; DWORD n; } sha256_t;
static const DWORD K256[64] = {
 0x428a2f98,0x71374491,0xb5c0fbcf,0xe9b5dba5,0x3956c25b,0x59f111f1,0x923f82a4,0xab1c5ed5,
 0xd807aa98,0x12835b01,0x243185be,0x550c7dc3,0x72be5d74,0x80deb1fe,0x9bdc06a7,0xc19bf174,
 0xe49b69c1,0xefbe4786,0x0fc19dc6,0x240ca1cc,0x2de92c6f,0x4a7484aa,0x5cb0a9dc,0x76f988da,
 0x983e5152,0xa831c66d,0xb00327c8,0xbf597fc7,0xc6e00bf3,0xd5a79147,0x06ca6351,0x14292967,
 0x27b70a85,0x2e1b2138,0x4d2c6dfc,0x53380d13,0x650a7354,0x766a0abb,0x81c2c92e,0x92722c85,
 0xa2bfe8a1,0xa81a664b,0xc24b8b70,0xc76c51a3,0xd192e819,0xd6990624,0xf40e3585,0x106aa070,
 0x19a4c116,0x1e376c08,0x2748774c,0x34b0bcb5,0x391c0cb3,0x4ed8aa4a,0x5b9cca4f,0x682e6ff3,
 0x748f82ee,0x78a5636f,0x84c87814,0x8cc70208,0x90befffa,0xa4506ceb,0xbef9a3f7,0xc67178f2};
#define ROR(x,n) (((x)>>(n))|((x)<<(32-(n))))
static void sha_block(sha256_t *c, const unsigned char *p) {
    DWORD w[64], a,b,d,e,f,g,h,cc,t1,t2; int i;
    for (i = 0; i < 16; i++) w[i] = (DWORD)p[4*i]<<24 | (DWORD)p[4*i+1]<<16 | (DWORD)p[4*i+2]<<8 | p[4*i+3];
    for (i = 16; i < 64; i++) w[i] = (ROR(w[i-2],17)^ROR(w[i-2],19)^(w[i-2]>>10)) + w[i-7] + (ROR(w[i-15],7)^ROR(w[i-15],18)^(w[i-15]>>3)) + w[i-16];
    a=c->s[0];b=c->s[1];cc=c->s[2];d=c->s[3];e=c->s[4];f=c->s[5];g=c->s[6];h=c->s[7];
    for (i = 0; i < 64; i++) {
        t1 = h + (ROR(e,6)^ROR(e,11)^ROR(e,25)) + ((e&f)^(~e&g)) + K256[i] + w[i];
        t2 = (ROR(a,2)^ROR(a,13)^ROR(a,22)) + ((a&b)^(a&cc)^(b&cc));
        h=g; g=f; f=e; e=d+t1; d=cc; cc=b; b=a; a=t1+t2;
    }
    c->s[0]+=a;c->s[1]+=b;c->s[2]+=cc;c->s[3]+=d;c->s[4]+=e;c->s[5]+=f;c->s[6]+=g;c->s[7]+=h;
}
static void sha_init(sha256_t *c) {
    static const DWORD iv[8] = {0x6a09e667,0xbb67ae85,0x3c6ef372,0xa54ff53a,0x510e527f,0x9b05688c,0x1f83d9ab,0x5be0cd19};
    memcpy(c->s, iv, sizeof iv); c->len = 0; c->n = 0;
}
static void sha_update(sha256_t *c, const unsigned char *p, DWORD n) {
    c->len += n;
    while (n) {
        DWORD k = 64 - c->n; if (k > n) k = n;
        memcpy(c->b + c->n, p, k); c->n += k; p += k; n -= k;
        if (c->n == 64) { sha_block(c, c->b); c->n = 0; }
    }
}
static void sha_final_hex(sha256_t *c, char out[65]) {
    unsigned __int64 bits = c->len * 8; int i; unsigned char pad = 0x80, z = 0, L[8];
    sha_update(c, &pad, 1);
    while (c->n != 56) sha_update(c, &z, 1);
    for (i = 0; i < 8; i++) L[i] = (unsigned char)(bits >> (56 - 8*i));
    sha_update(c, L, 8);
    for (i = 0; i < 32; i++) sprintf_s(out + 2*i, 3, "%02x", (c->s[i/4] >> (24 - 8*(i%4))) & 0xff);
}
static int sha256_file(const wchar_t *path, char out[65]) {
    static unsigned char buf[65536]; sha256_t c; DWORD got;
    HANDLE f = CreateFileW(path, GENERIC_READ, FILE_SHARE_READ, NULL, OPEN_EXISTING, FILE_FLAG_SEQUENTIAL_SCAN, NULL);
    if (f == INVALID_HANDLE_VALUE) return 0;
    sha_init(&c);
    while (ReadFile(f, buf, sizeof buf, &got, NULL) && got) sha_update(&c, buf, got);
    CloseHandle(f);
    sha_final_hex(&c, out);
    return 1;
}
static int sha256_selftest(void) {     // NIST vector: SHA-256("abc")
    sha256_t c; char h[65];
    sha_init(&c); sha_update(&c, (const unsigned char *)"abc", 3); sha_final_hex(&c, h);
    return strcmp(h, "ba7816bf8f01cfea414140de5dae2223b00361a396177a9cb410ff61f20015ad") == 0;
}

// ---- in-memory build checks ----------------------------------------------------------------
static int memeq(DWORD va, const char *s, size_t n) { char tmp[32]; return n <= sizeof tmp && rdmem(va, tmp, n) && !memcmp(tmp, s, n); }
static int build_ok(void) {
    DWORD v;
    if (!memeq(VA_STR_MAINCAM2, "MainCamera2", 12)) return 0;
    if (!memeq(VA_STR_HITMANGR2, "HitmanGround2", 14)) return 0;
    if (!rd32(VA_VT_ZFFHERO + 0x154, &v) || v != VA_FN_HEROINIT) return 0;
    if (!rd32(VA_VT_GEOMBUFFER + 4, &v) || v != VA_FN_CREATEGEOM) return 0;
    return 1;
}

// ---- save redirection ----------------------------------------------------------------------
typedef HRESULT(WINAPI *SHGKFP)(REFKNOWNFOLDERID, DWORD, HANDLE, PWSTR *);
static SHGKFP g_realSHGKFP;
static volatile LONG g_redirects;
static HRESULT WINAPI hookSHGKFP(REFKNOWNFOLDERID id, DWORD flags, HANDLE tok, PWSTR *out) {
    if (out && IsEqualGUID(id, &FOLDERID_RoamingAppData)) {
        size_t n = (wcslen(g_userdata) + 1) * sizeof(wchar_t);
        *out = (PWSTR)CoTaskMemAlloc(n);
        if (!*out) { logf("redirect: CoTaskMemAlloc failed"); die("cannot return redirected path"); return E_OUTOFMEMORY; }
        memcpy(*out, g_userdata, n);
        InterlockedIncrement(&g_redirects);
        logf("SHGetKnownFolderPath(RoamingAppData) -> %ls (call #%ld)", g_userdata, g_redirects);
        return S_OK;
    }
    logf("SHGetKnownFolderPath(other folder) passed through");
    return g_realSHGKFP(id, flags, tok, out);
}
static int make_dir_chain(void) {
    wchar_t p[MAX_PATH], sp[MAX_PATH]; DWORD a;
    if (!CreateDirectoryW(g_userdata, NULL) && GetLastError() != ERROR_ALREADY_EXISTS) return 0;
    if (wcscpy_s(p, MAX_PATH, g_userdata) || wcscat_s(p, MAX_PATH, L"\\IO Interactive")) return 0;
    if (!CreateDirectoryW(p, NULL) && GetLastError() != ERROR_ALREADY_EXISTS) return 0;
    if (wcscat_s(p, MAX_PATH, L"\\Freedom Fighters")) return 0;
    if (!CreateDirectoryW(p, NULL) && GetLastError() != ERROR_ALREADY_EXISTS) return 0;
    a = GetFileAttributesW(p);
    if (a == INVALID_FILE_ATTRIBUTES || !(a & FILE_ATTRIBUTE_DIRECTORY)) return 0;
    // the game converts the path with GetShortPathNameW and falls back to "\" if that fails
    if (!GetShortPathNameW(g_userdata, sp, MAX_PATH)) return 0;
    logf("userdata ok: %ls (short: %ls)", p, sp);
    return 1;
}
static int patch_iat(void) {
    DWORD *slot = (DWORD *)VA_IAT_SHGKFP, cur = 0, old, check = 0;
    HMODULE sh = GetModuleHandleW(L"shell32.dll");
    FARPROC real = sh ? GetProcAddress(sh, "SHGetKnownFolderPath") : NULL;
    if (!real) { logf("shell32!SHGetKnownFolderPath not resolved"); return 0; }
    if (!rd32((DWORD)slot, &cur) || cur != (DWORD)real) {
        logf("IAT slot %08lx holds %08lx, expected %p (imports not bound or other build)", (DWORD)slot, cur, real);
        return 0;
    }
    g_realSHGKFP = (SHGKFP)real;
    if (!VirtualProtect(slot, 4, PAGE_READWRITE, &old)) return 0;
    *slot = (DWORD)hookSHGKFP;
    VirtualProtect(slot, 4, old, &old);
    if (!rd32((DWORD)slot, &check) || check != (DWORD)hookSHGKFP) return 0;
    logf("IAT slot %08lx: %p -> %p", (DWORD)slot, real, hookSHGKFP);
    return 1;
}

// ---- read-only probe -----------------------------------------------------------------------
static DWORD find_geombuffer(int *embedded) {
    DWORD a, v, w;
    for (a = VA_DATA_START; a < VA_DATA_START + VA_DATA_SIZE; a += 4) {
        if (!rd32(a, &v)) continue;
        if (v == VA_VT_GEOMBUFFER) { *embedded = 1; return a; }
        if (v >= 0x10000u && rd32(v, &w) && w == VA_VT_GEOMBUFFER) { *embedded = 0; return a; }
    }
    return 0;
}
static DWORD WINAPI probe_thread(LPVOID unused) {
    DWORD lastsig = 0xFFFFFFFFu; unsigned n;
    (void)unused;
    Sleep(3000);
    for (n = 0;; n++) {
        DWORD eng = 0, ff = 0, mp = 0, sig = 0; int i, len = 0; char line[1200];
        rd32(VA_G_ENGINE, &eng); rd32(VA_G_FFGAME, &ff);
        if (eng) rd32(eng + OFF_ENGINE_MPFLAG, &mp);
        len += sprintf_s(line + len, sizeof line - len, "engine=%08lx ffgame=%08lx MPflag=%lu heroes:", eng, ff, mp);
        for (i = 0; i < 5; i++) {
            DWORD h = 0, vt = 0, idx = 0, cam = 0;
            if (ff && rd32(ff + OFF_HERO_TABLE + i * 4, &h) && h) {
                rd32(h, &vt); rd32(h + OFF_HERO_INDEX, &idx); rd32(h + OFF_HERO_CAMERA, &cam);
                len += sprintf_s(line + len, sizeof line - len, " [%d]=%08lx vt=%08lx%s idx=%lu camId=%08lx",
                                 i, h, vt, vt == VA_VT_ZFFHERO ? "(ZFFHERO)" : "", idx, cam);
                sig = sig * 31 + h + idx * 7 + cam;
            } else {
                len += sprintf_s(line + len, sizeof line - len, " [%d]=-", i);
            }
        }
        sig = sig * 31 + eng + ff * 3 + mp;
        if (sig != lastsig || n % 15 == 0) {
            logf("%s", line);
            if (sig != lastsig) {
                int emb = 0; DWORD gb = find_geombuffer(&emb);
                if (gb) logf("  ZGeomBuffer: %s %08lx", emb ? "object embedded in .data at" : "pointer in .data at", gb);
                else    logf("  ZGeomBuffer: not found in .data");
            }
            lastsig = sig;
        }
        Sleep(2000);
    }
}

#ifdef FF_RELEASE
// The launcher keeps the window and graphics settings in the normal user folder, and the keys are there too; the game, sent to its own folder, would not see them. Only reads there.
static void take_setting(const wchar_t *name) {
    wchar_t a[MAX_PATH], b[MAX_PATH]; WIN32_FILE_ATTRIBUTE_DATA fa, fb; DWORD n = GetEnvironmentVariableW(L"APPDATA", a, MAX_PATH);
    if (!n || n >= MAX_PATH || wcslen(a) + 60 > MAX_PATH || wcslen(g_userdata) + 60 > MAX_PATH) return;
    wcscat_s(a, MAX_PATH, L"\\IO Interactive\\Freedom Fighters\\"); wcscat_s(a, MAX_PATH, name); swprintf_s(b, MAX_PATH, L"%s\\IO Interactive\\Freedom Fighters\\%s", g_userdata, name);
    if (!GetFileAttributesExW(a, GetFileExInfoStandard, &fa)) { logf("settings: no %ls in the normal folder", name); return; }
    if (GetFileAttributesExW(b, GetFileExInfoStandard, &fb) && CompareFileTime(&fb.ftLastWriteTime, &fa.ftLastWriteTime) >= 0) return;
    logf("settings: %ls taken from the normal folder, %s", name, CopyFileW(a, b, FALSE) ? "ok" : "FAILED");
}
// Nothing is changed yet: the game goes on as the plain game.
#define NOMOD(why) { logf("mod OFF: %s", why); return TRUE; }
#else
#define NOMOD(why) { die(why); return FALSE; }
#endif
// ---- entry ---------------------------------------------------------------------------------
BOOL WINAPI DllMain(HINSTANCE inst, DWORD reason, LPVOID res) {
    wchar_t exe[MAX_PATH], dir[MAX_PATH], logp[MAX_PATH], low[MAX_PATH], *p; char hash[65]; HANDLE th;
    (void)res;
    if (reason != DLL_PROCESS_ATTACH) return TRUE;
    DisableThreadLibraryCalls(inst);
    if (!GetModuleFileNameW(NULL, exe, MAX_PATH)) { TerminateProcess(GetCurrentProcess(), 0xFE); return FALSE; }
    wcscpy_s(dir, MAX_PATH, exe);
    p = wcsrchr(dir, L'\\'); if (p) *p = 0;
#ifdef FF_PLAYER
    SetEnvironmentVariableA("FFCOOP_DEAF", NULL);
    { wchar_t old[MAX_PATH]; swprintf_s(logp, MAX_PATH, L"%s\\" LOGNAME, dir); swprintf_s(old, MAX_PATH, L"%s\\splitscreen_old.log", dir); MoveFileExW(logp, old, MOVEFILE_REPLACE_EXISTING); }
#endif
    swprintf_s(logp, MAX_PATH, L"%s\\" LOGNAME, dir);
    g_log = CreateFileW(logp, FILE_APPEND_DATA, FILE_SHARE_READ, NULL, OPEN_ALWAYS, FILE_ATTRIBUTE_NORMAL, NULL);
    logf("---- ffprobe loaded; exe=%ls", exe);

    wcscpy_s(low, MAX_PATH, exe); _wcslwr_s(low, MAX_PATH);
#ifndef FF_RELEASE
    if (wcsstr(low, L"\\steamapps\\")) { die("running inside a Steam library: this proxy is for the test copy only"); return FALSE; }
#endif
    if (!sha256_selftest()) NOMOD("SHA-256 self-test failed")
    if (!sha256_file(exe, hash)) NOMOD("cannot read exe for hashing")
    logf("exe SHA-256 %s", hash);
    if (strcmp(hash, EXPECTED_SHA256)) NOMOD("exe SHA-256 mismatch: unknown build, addresses would be wrong")
    g_delta = (DWORD)GetModuleHandleW(NULL) - 0x00400000u;
    logf("image base %08lx (delta %08lx)", 0x00400000u + g_delta, g_delta);
    if (!build_ok()) NOMOD("in-memory build check failed")
    logf("build checks ok");

    { char b[4] = {0}; int test = GetEnvironmentVariableA("FFCOOP_DEAF", b, 4) && b[0] == '1';   // scripted test runs have their own profiles: the owner's are never touched
      swprintf_s(g_userdata, MAX_PATH, test ? L"%s\\userdata_test" : L"%s\\userdata", dir); }
    if (!make_dir_chain()) NOMOD("cannot create/verify userdata folder")
    if (!patch_iat()) NOMOD("save redirection could not be installed")
#ifdef FF_RELEASE
    take_setting(L"Freedom.ini"); take_setting(L"Keyboard.cfg");
#endif
    logf("save redirection active");

    th = CreateThread(NULL, 0, probe_thread, NULL, 0, NULL);
    if (th) CloseHandle(th); else logf("probe thread not started (game continues, redirection still active)");
    return TRUE;
}
