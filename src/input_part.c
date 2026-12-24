// ---- in-process keyboard injection (game ignores posted keys; DirectInput is FOREGROUND-only) ---
#define VA_IAT_DI8CREATE (0x00676018u + g_delta)
#define VA_IAT_GETKBSTATE (0x006761A4u + g_delta)
typedef UINT(WINAPI *MVK)(UINT, UINT);
static UINT MapVK(UINT sc) { static MVK f; if (!f) f = (MVK)GetProcAddress(GetModuleHandleW(L"user32.dll"), "MapVirtualKeyA"); return f ? f(sc & 0x7f, 1) : 0; }
static void *g_kbd;                       // IDirectInputDevice8A* of the keyboard
static struct { BYTE sc; BYTE down; } g_q[64];
static volatile LONG g_qh, g_qt;
static DWORD g_kbobj;                     // game's ZInputWintelDeviceKeyboard: +0xd device, +0xc enabled, +0x1b1 acquired
static BYTE g_held[256]; static DWORD g_upat[256]; static DWORD g_seq = 0x40000000u, g_kbreads;
static const GUID kGuidKbd = {0x6F1D2B61,0xD5A0,0x11CF,{0xBF,0xC7,0x44,0x45,0x53,0x54,0x00,0x00}};
static int swap_ptr(void **slot, void *nw, void **old) {
    DWORD o; if (*slot == nw) return 1; if (old) *old = *slot;
    if (!VirtualProtect(slot, 4, PAGE_EXECUTE_READWRITE, &o)) return 0;
    *slot = nw; VirtualProtect(slot, 4, o, &o); return 1;
}
static void q_push(BYTE sc, BYTE down) { g_q[g_qh % 64].sc = sc; g_q[g_qh % 64].down = down; g_qh++; g_held[sc] = down; }
static void key_press(BYTE sc, DWORD ms) { q_push(sc, 0x80); g_upat[sc] = GetTickCount() + ms; if (!g_upat[sc]) g_upat[sc] = 1; }
#define OFF_ENGINE_ACTIVE 0x1B44u          // "window active": the main loop reads input only when non-zero
static int in_front(void);
static int g_deaf = -1;   // test mode: real input is ignored, so the PC can be used during a run
static int deaf(void) { if (g_deaf < 0) { char b[4] = {0}; g_deaf = GetEnvironmentVariableA("FFCOOP_DEAF", b, 4) && b[0] == '1'; } return g_deaf; }
static void key_tick(void) {
    static DWORD saved, until; static int forced; int i, held = 0; DWORD n = GetTickCount(), eng = R(VA_G_ENGINE);
    for (i = 0; i < 256; i++) { if (g_upat[i] && (int)(n - g_upat[i]) >= 0) { g_upat[i] = 0; q_push((BYTE)i, 0); } held |= g_held[i]; }
    if (!eng || !g_kbobj || R(g_kbobj + 0xd) != (DWORD)g_kbd) return;
    if (held || g_qt != g_qh) {
        if (!forced) { saved = R(eng + OFF_ENGINE_ACTIVE); forced = 1; }
        until = n + 150;
        *(DWORD *)(eng + OFF_ENGINE_ACTIVE) = 1; *(BYTE *)(g_kbobj + 0xc) = 1; *(BYTE *)(g_kbobj + 0x1b1) = 1;
    } else if (forced && (int)(n - until) >= 0) { *(DWORD *)(eng + OFF_ENGINE_ACTIVE) = in_front() ? 1 : 0; (void)saved; forced = 0; }
}
typedef HRESULT(WINAPI *ACQ)(void *); typedef HRESULT(WINAPI *GDS)(void *, DWORD, void *);
typedef HRESULT(WINAPI *GDD)(void *, DWORD, BYTE *, DWORD *, DWORD); typedef HRESULT(WINAPI *CDEV)(void *, REFGUID, void **, void *);
typedef HRESULT(WINAPI *DI8C)(HINSTANCE, DWORD, REFIID, void **, void *); typedef BOOL(WINAPI *GKS)(BYTE *);
static ACQ o_acq; static GDS o_gds; static GDD o_gdd; static CDEV o_cdev; static DI8C o_di8c; static GKS o_gks;
static int in_front(void) {
    typedef HWND(WINAPI *GFW)(void); typedef DWORD(WINAPI *GWT)(HWND, DWORD *); static GFW gf; static GWT gt; DWORD pid = 0;
    if (!gt) { HMODULE u = GetModuleHandleW(L"user32.dll"); gf = (GFW)GetProcAddress(u, "GetForegroundWindow"); gt = (GWT)GetProcAddress(u, "GetWindowThreadProcessId"); if (!gf || !gt) { gt = NULL; return 0; } }
    gt(gf(), &pid); return pid == GetCurrentProcessId();
}
static HRESULT WINAPI hAcq(void *t) { HRESULT r = o_acq(t); return (t == g_kbd && FAILED(r)) ? S_OK : r; }
static HRESULT WINAPI hGds(void *t, DWORD n, void *p) {
    HRESULT r = o_gds(t, n, p);
    if (FAILED(r) && t == g_kbd && in_front()) { o_acq(t); r = o_gds(t, n, p); }
    if (deaf() && SUCCEEDED(r) && p) memset(p, 0, n);
    if (t == g_kbd && n == 256) { int i; g_kbreads++; if (FAILED(r)) { memset(p, 0, 256); r = S_OK; } for (i = 0; i < 256; i++) ((BYTE *)p)[i] |= g_held[i]; }
    return r;
}
static HRESULT WINAPI hGdd(void *t, DWORD cb, BYTE *out, DWORD *cnt, DWORD fl) {
    DWORD cap = cnt ? *cnt : 0, n; HRESULT r = o_gdd(t, cb, out, cnt, fl);
    if (FAILED(r) && t == g_kbd && cnt && in_front()) { o_acq(t); *cnt = cap; r = o_gdd(t, cb, out, cnt, fl); }
    if (deaf() && cnt && SUCCEEDED(r)) *cnt = 0;
    if (t != g_kbd || !cnt) return r;
    g_kbreads++;
    if (FAILED(r)) { *cnt = 0; r = S_OK; }
    if (!out || (fl & 1)) return r;
    for (n = *cnt; n < cap && g_qt != g_qh; n++, g_qt++) {
        DWORD *e = (DWORD *)(out + n * cb); memset(e, 0, cb);
        e[0] = g_q[g_qt % 64].sc; e[1] = g_q[g_qt % 64].down; e[2] = GetTickCount(); e[3] = g_seq++;
    }
    *cnt = n; return r;
}
static HRESULT WINAPI hCdev(void *t, REFGUID g, void **out, void *u) {
    HRESULT r = o_cdev(t, g, out, u);
    logf("DirectInput device created: guid %08lx-%04x-%04x result %08lx", g->Data1, g->Data2, g->Data3, r);
    if (SUCCEEDED(r) && out && *out && IsEqualGUID(g, &kGuidKbd)) {
        void **vt = *(void ***)*out; g_kbd = *out; g_kbobj = (DWORD)out - 0xd;
        swap_ptr(&vt[7], hAcq, (void **)&o_acq); swap_ptr(&vt[9], hGds, (void **)&o_gds); swap_ptr(&vt[10], hGdd, (void **)&o_gdd);
        logf("keyboard device %p hooked", *out);
    }
    return r;
}
static HRESULT WINAPI hDi8c(HINSTANCE h, DWORD v, REFIID i, void **out, void *u) {
    HRESULT r = o_di8c(h, v, i, out, u);
    if (SUCCEEDED(r) && out && *out) swap_ptr(&(*(void ***)*out)[3], hCdev, (void **)&o_cdev);
    return r;
}
static BOOL WINAPI hGks(BYTE *p) {
    BOOL r = o_gks(p); int i; g_kbreads++; if (deaf()) memset(p, 0, 256);
    for (i = 1; i < 256; i++) if (g_held[i]) { UINT vk = MapVK((UINT)i); if (vk && vk < 256) p[vk] |= 0x80; }
    return r;
}
// ---- player 2 gamepad: own action objects for hero 2's ZActionControlMap (player 1 keeps T1Control) ----
#define VA_IAT_XINPUT   (0x006762C8u + g_delta)
#define VA_SLOT_CMTICK  (0x006B1EDCu + 0x3Cu + g_delta)   // ZActionControlMap per-frame method
#define VA_FN_CMTICK    (0x005B3350u + g_delta)
#define VA_SLOT_ANALOG  (0x0067A7A4u + 0x24u + g_delta)   // action map: analog value of an action
typedef struct { DWORD pkt; WORD btn; BYTE lt, rt; short lx, ly, rx, ry; } PADST;
typedef DWORD(WINAPI *XGS)(DWORD, PADST *); typedef DWORD(__fastcall *ANA)(DWORD, DWORD, DWORD); typedef DWORD(__fastcall *TICK)(DWORD, DWORD);
static XGS o_xgs; static ANA o_ana; static TICK o_tick;
static PADST g_script[3]; static DWORD g_scriptuntil[3]; static DWORD g_p2ticks;
//ASSIGN
static int g_want[3], g_dev[3] = {0, D_KB, D_NONE}, g_players = 2; static unsigned g_have, g_fake = 4;      // g_fake: the pads that are "connected" in test mode
typedef struct { DWORD size, flags, x, y, z, r, u, v, btn, num, pov, r1, r2; } JOYEX;
typedef struct { WORD mid, pid; char name[32]; UINT x0, x1, y0, y1, z0, z1, nb, p0, p1, r0, r1, u0, u1, v0, v1, caps, maxa, na, maxb; char key[32], oem[260]; } JOYCAP;
typedef UINT(WINAPI *JPOS)(UINT, JOYEX *); typedef UINT(WINAPI *JCAP)(UINT, JOYCAP *, UINT);
static JPOS o_jpos; static int g_joy[2] = {-1, -1}; static JOYCAP g_jcap[2];      // USB pads that are not XInput ones
static void scan_joy(int nx) {             // nx = XInput pads connected: Windows lists those here too, always with 5 axes
    HMODULE m; static JCAP jc; JOYEX e; JOYCAP c; UINT i; int k = 0, was0 = g_joy[0], was1 = g_joy[1]; if (!o_jpos) { m = LoadLibraryW(L"winmm.dll"); if (!m) return; o_jpos = (JPOS)GetProcAddress(m, "joyGetPosEx"); jc = (JCAP)GetProcAddress(m, "joyGetDevCapsA"); } if (!o_jpos || !jc) return;
    g_joy[0] = g_joy[1] = -1;
    for (i = 0; i < 16 && k < 2; i++) {
        memset(&e, 0, sizeof e); e.size = sizeof e; e.flags = 0xff; if (o_jpos(i, &e) || jc(i, &c, sizeof c)) continue;
        if (c.na < 4 || c.nb < 10 || (nx && c.na == 5)) continue; g_joy[k] = (int)i; g_jcap[k] = c; k++;
        if ((int)i != was0 && (int)i != was1) logf("usb pad %u: id %04x:%04x axes %u buttons %u now x %lu y %lu z %lu r %lu btn %lx pov %lu", i, c.mid, c.pid, c.na, c.nb, e.x, e.y, e.z, e.r, e.btn, e.pov);
    }
}
static int start_page(void);               // the start menu's split screen page is open: look for pads more often
static void dev_scan(int now) {            // which pads are there, and who gets which
    static DWORD last; static int done; DWORD n = GetTickCount(), i; unsigned h = 0; int nx = 0, o[3] = {0}; PADST st;
    if (!now && done && n - last < (start_page() ? 1000u : g_dev[2] == D_NONE ? 5000u : 3000u)) return; done = 1; last = n;
    if (deaf()) h = g_fake; else { for (i = 0; i < 4; i++) if (o_xgs && o_xgs(i, &st) == 0) { h |= 1u << (D_X1 + i); nx++; } if (start_page() || (g_joy[0] < 0 && (nx < 1 || g_want[1] >= D_U1 || g_want[2] >= D_U1))) scan_joy(nx);   /* the search is slow: not while a found pad still answers */ for (i = 0; i < 2; i++) if (g_joy[i] >= 0) h |= 1u << (D_U1 + i); }
    assign(h, g_players, g_want, o); if (h != g_have || o[1] != g_dev[1] || o[2] != g_dev[2]) logf("controls: pads %x, chosen %d %d, player 1 gets %d, player 2 gets %d (1 keyboard, 2-5 XInput, 6-7 usb)", h >> 2, g_want[1], g_want[2], o[1], o[2]);
    g_have = h; g_dev[1] = o[1]; g_dev[2] = o[2];
}
static short jaxis(DWORD v, UINT lo, UINT hi, int inv) {
    double f = hi > lo ? ((double)v - lo) / (hi - lo) * 2.0 - 1.0 : 0.0; if (f > 1) f = 1; if (f < -1) f = -1; return (short)((inv ? -f : f) * 32767);
}
// Button order of PS2-style USB pads (0810:0001 and alike): triangle circle cross square L2 R2 L1 R1 select start L3 R3; right stick = r (x), z (y).
static int joy_state(int k, PADST *st) {
    static const WORD bm[12] = { 0x8000, 0x2000, 0x1000, 0x4000, 0, 0, 0x100, 0x200, 0x20, 0x10, 0x40, 0x80 };
    static DWORD lt; JOYEX e; JOYCAP *c = &g_jcap[k]; int i; DWORD n = GetTickCount();
    if (g_joy[k] < 0) return 0;
    memset(&e, 0, sizeof e); e.size = sizeof e; e.flags = 0xff; memset(st, 0, sizeof *st);
    if (o_jpos((UINT)g_joy[k], &e)) { logf("usb pad %d lost", k + 1); g_joy[k] = -1; dev_scan(1); return 0; }
    st->lx = jaxis(e.x, c->x0, c->x1, 0); st->ly = jaxis(e.y, c->y0, c->y1, 1);
    st->rx = jaxis(e.r, c->r0, c->r1, 0); st->ry = jaxis(e.z, c->z0, c->z1, 1);
    for (i = 0; i < 12; i++) if (e.btn & (1u << i)) st->btn |= bm[i];
    if (e.btn & 0x10) st->lt = 255; if (e.btn & 0x20) st->rt = 255;
    if (e.pov != 0xffff && e.pov <= 36000) { if (e.pov >= 31500 || e.pov <= 4500) st->btn |= 1; if (e.pov >= 4500 && e.pov <= 13500) st->btn |= 8; if (e.pov >= 13500 && e.pov <= 22500) st->btn |= 2; if (e.pov >= 22500 && e.pov <= 31500) st->btn |= 4; }
    if (n - lt > 60000) { lt = n; logf("usb pad raw: x %lu y %lu z %lu r %lu btn %lx pov %lu", e.x, e.y, e.z, e.r, e.btn, e.pov); }
    return 1;
}
static int dev_read(int d, PADST *st) {    // one device, whoever it belongs to
    memset(st, 0, sizeof *st); if (deaf() || d < D_X1) return 0; return d < D_U1 ? o_xgs((DWORD)(d - D_X1), st) == 0 : joy_state(d - D_U1, st);
}
static int chosen(void) { return g_players > 1 && (g_want[1] != D_AUTO || g_want[2] != D_AUTO); }
static int single(void) { return g_players < 2; }
static int on_pad(int p) { return p == 1 && single() ? (g_have & ~(1u << D_KB)) != 0 : g_dev[p] != D_KB; }
static int pad_used(const PADST *s) { return s->btn || s->lt > 60 || s->rt > 60 || abs(s->lx) > 8000 || abs(s->ly) > 8000 || abs(s->rx) > 6500 || abs(s->ry) > 6500; }
static int any_pad(PADST *st) {            // single player: the pad somebody is using, else the first one at rest
    PADST a; int d, k = 0; memset(st, 0, sizeof *st); for (d = D_X1; d < D_END; d++) if ((g_have & (1u << d)) && dev_read(d, &a)) { if (!k++ || pad_used(&a)) *st = a; if (pad_used(&a)) break; } return k != 0;
}
static int pl_read(int p, PADST *st) {     // the pad of player p: 0 = none
    if (g_scriptuntil[p] && (int)(g_scriptuntil[p] - GetTickCount()) > 0) { *st = g_script[p]; return 1; }
    g_scriptuntil[p] = 0; memset(st, 0, sizeof *st); if (deaf()) return 0; dev_scan(0); if (p == 1 && single()) return any_pad(st); if (on_pad(p)) return dev_read(g_dev[p], st);
    if (p == 1 && !chosen() && g_dev[2] > D_X1 && g_dev[2] < D_U1) return dev_read(D_X1, st); return 0;      // never chosen, two XInput pads: the game itself reads the first one for player 1
}
static int p2_read(PADST *st) { return pl_read(2, st); }
static int key_down(BYTE sc, int vk); static DWORD g_mapin[3], g_popen[3];
static int start_menu(void);               // the start menu is on the screen (no level yet)
static DWORD WINAPI hXgs(DWORD i, PADST *st) {      // the game's own pad reading (player 1, first pad only, looked for once at the start)
    static int had; DWORD r; if (deaf()) return 1167; dev_scan(0);
    if (single() && !start_menu()) { r = o_xgs(i, st); if (r) return r; if (!had) return 1167; memset((BYTE *)st + 4, 0, sizeof *st - 4); return 0; }      // the mod reads it, see any_pad
    if (!chosen() && (int)i + D_X1 == g_dev[2]) return 1167;
    r = o_xgs(i, st); if (r) return r; if (!chosen() && !start_menu()) { had = 1; return 0; } if (chosen() && !had) return 1167;
    had = 1; memset((BYTE *)st + 4, 0, sizeof *st - 4); return 0;      // the mod reads this pad itself: for the game it is connected and at rest
}
enum { A_FWD, A_BACK, A_LEFT, A_RIGHT, A_WALK, A_AIM, A_HFIRE, A_TFIRE, A_USE, A_CLOSE, A_INV, A_DEF, A_ATT, A_FORM, A_TJUMP, A_HJUMP, A_CROUCH, A_WUP, A_WDN, A_N };
static const WORD g_aoff[A_N] = { 0x6b, 0x6f, 0x73, 0x77, 0x8b, 0x8f, 0x93, 0x97, 0x9b, 0x9f, 0xa7, 0xab, 0xaf, 0xb3, 0xbf, 0xc3, 0xc7, 0xeb, 0xef };
static DWORD g_act[3][A_N][16]; static BYTE g_aval[3][A_N];      // type 2 action: [0]=2, byte +0x15 = pressed (cleared on read)
static DWORD __fastcall hAna(DWORD self, DWORD edx, DWORD h) {
    if (h >= (DWORD)g_act && h < (DWORD)g_act + sizeof g_act) return (&g_aval[0][0])[(h - (DWORD)g_act) / sizeof g_act[0][0]];
    return o_ana(self, edx, h);
}
static BYTE axis(int v) { v = v < 0 ? 0 : v; return (BYTE)(v < 8000 ? 0 : (v - 8000) * 127 / (32767 - 8000)); }
static float look(short v) { float f = v / 32767.0f, a = f < 0 ? -f : f; return a < 0.2f ? 0.0f : f * a; }
// Up, down and left of the cross give three different orders, so only one may count: a press between two (common on cheap pads) used to give both and the last won.
static void one_dpad(int p, PADST *st) {
    static WORD keeps[3]; WORD keep = keeps[p], d = st->btn & 0xf;
    if (!(d & (d - 1))) keep = d; else { if (!(d & keep) || !keep) keep = d & 3 ? d & 3 : d & 0xc; if (keep & (keep - 1)) keep &= (WORD)-(short)keep; d = keep; }
    keeps[p] = keep; st->btn = (WORD)((st->btn & ~0xf) | d);
}
static void share_cheat(DWORD h1) {        // the cheat that swaps the weapons is a timer in the HUD of whoever typed it: give it to player 2's as well
    DWORD ff = R(VA_G_FFGAME), h2 = ff ? R(ff + OFF_HERO_TABLE + 8) : 0, a = R(h1 + 0x852), b = h2 ? R(h2 + 0x852) : 0;
    if (a && b && a != b && RF(a + 0x22e3) > 0.0f && RF(b + 0x22e3) <= 0.0f) { *(float *)(b + 0x22e3) = RF(a + 0x22e3); logf("weapon cheat: player 2 gets his own set"); }
}
static int g_menuopen;                      // set by menu_pad: the pad then belongs to the menu
// Player 1's map holds the game's own actions (keyboard, mouse). They are remembered here, so that they can go to player 2 and come back.
static DWORD g_nat[(0x163 - 0x6b) / 4 + 1], g_natmap;
static int ours(DWORD v) { return v >= (DWORD)g_act && v < (DWORD)g_act + sizeof g_act; }
static void nat_learn(DWORD self, DWORD hero) {
    int i, k = 0; static DWORD of; static BYTE zero[sizeof g_nat / 4]; if (self != g_natmap || hero != of) { memset(g_nat, 0, sizeof g_nat); memset(zero, 0, sizeof zero); g_natmap = self; of = hero; }
    for (i = 0; i < (int)(sizeof g_nat / 4); i++) { DWORD v = R(self + 0x6b + 4 * i); if (v && !ours(v)) { if (g_nat[i] != v) k++; g_nat[i] = v; } } if (k) logf("controls: %d keyboard actions of player 1 noted", k);
}
static DWORD __fastcall hTick(DWORD self, DWORD edx) {
    DWORD hero = R(self + 0x5f), eng = R(VA_G_ENGINE), ff = R(VA_G_FFGAME), n = GetTickCount(), act, r; PADST st; float ox, oy, dt; int i, p; BYTE *av;
    static DWORD prev[3]; static WORD pbs[3]; static BYTE prts[3]; static int mutes[3], used, kbmute, padnow; WORD pb; BYTE prt;
    p = !hero || !ff ? 0 : R(ff + OFF_HERO_TABLE + 8) == hero ? 2 : R(ff + OFF_HERO_TABLE + 4) == hero ? 1 : 0;
    if (deaf()) *(float *)(eng + 0x9f3) = *(float *)(eng + 0x9f7) = 0.0f;      // tests: the game is not in front and keeps the last real mouse movement
    if (p) dev_scan(0); if (p == 1) nat_learn(self, hero);
    if (g_menuopen) kbmute = 1; else if (kbmute && !key_down(1, 0x1b) && !key_down(0x1c, 13)) kbmute = 0;      // the Esc that closes the map must not open the pause menu as well
    if (p == 1 && single()) { static DWORD at; padnow = 0; if (on_pad(1) && pl_read(1, &st) && pad_used(&st)) at = n | 1; if (at && (int)(n - at) < 300) padnow = 1; else { at = 0; pbs[1] = 0; prts[1] = 0; prev[1] = 0; } }      // a little longer than the last touch, so that every release arrives
    if (p != 2 && !(p == 1 && (single() ? padnow : on_pad(1)))) {
        if (p == 1 && used) { used = 0; for (i = 0; i < (int)(sizeof g_nat / 4); i++) *(DWORD *)(self + 0x6b + 4 * i) = g_nat[i]; if (!single()) logf("controls: keyboard back to player 1"); }
        if (g_held[0x46] && !R(eng + OFF_ENGINE_ACTIVE)) {   // test mode (Scroll Lock held): no pause menu on focus loss
            *(DWORD *)(eng + OFF_ENGINE_ACTIVE) = 1; r = o_tick(self, edx); *(DWORD *)(eng + OFF_ENGINE_ACTIVE) = 0; return r;
        }
        if (p == 1 && kbmute && (hero_of(2) || (single() && on_pad(1)))) {
            DWORD keep[sizeof g_nat / 4]; memcpy(keep, (void *)(self + 0x6b), sizeof keep); memset((void *)(self + 0x6b), 0, sizeof keep); r = o_tick(self, edx); memcpy((void *)(self + 0x6b), keep, sizeof keep); return r;
        }
        r = o_tick(self, edx); if (p == 1) share_cheat(hero); return r;
    }
    if (p == 2) g_p2ticks++; act = R(eng + OFF_ENGINE_ACTIVE);
    if (p == 2 && !on_pad(2)) {              // keyboard and mouse in player 2's hands: player 1's own actions in his map, the mouse as it is
        for (i = 0; i < (int)(sizeof g_nat / 4); i++) *(DWORD *)(self + 0x6b + 4 * i) = g_natmap && !kbmute && n - g_popen[1] >= 400 ? g_nat[i] : 0;      // not while player 1's pad sends Esc
        if (g_held[0x46]) *(DWORD *)(eng + OFF_ENGINE_ACTIVE) = 1; r = o_tick(self, edx); if (g_held[0x46]) *(DWORD *)(eng + OFF_ENGINE_ACTIVE) = act; return r;
    }
    if (p == 1) used = 1; av = g_aval[p]; pb = pbs[p]; prt = prts[p]; memset(&st, 0, sizeof st);
    pl_read(p, &st); one_dpad(p, &st);
    if (g_menuopen) mutes[p] = 1; else if (mutes[p] && !st.btn) mutes[p] = 0; if (mutes[p]) memset(&st, 0, sizeof st);   // until every button is let go, or the A that leaves the menu makes him jump
    memset(av, 0, A_N);
    av[A_FWD] = axis(st.ly); av[A_BACK] = axis(-st.ly); av[A_LEFT] = axis(-st.lx); av[A_RIGHT] = axis(st.lx);
#define B(a, m) if (st.btn & (m)) av[a] = 127
#define E(a, m) if ((st.btn & (m)) && !(pb & (m))) av[a] = 127
    B(A_HJUMP, 0x1000); E(A_TJUMP, 0x1000); B(A_CROUCH, 0x2000); E(A_USE, 0x4000); E(A_CLOSE, 0x8000);   // A B X Y
    B(A_INV, 0x100); if ((st.btn & 0x200) && !(pb & 0x200) && !is_dead(hero)) next_item(hero); B(A_WALK, 0x40);                                                   // LB wheel, RB next item, L3
    B(A_ATT, 1); B(A_DEF, 2); B(A_FORM, 4);                                                              // d-pad up, down, left
    if (st.lt > 60) av[A_AIM] = 127;
    if (st.rt > 60) { av[A_HFIRE] = 127; if (prt <= 60) av[A_TFIRE] = 127; }
    if (p == 1 && n - g_mapin[2] < 300 && key_down(0x12, 69)) av[A_USE] = 127;      // the base map listens to player 1 only: player 2 at the map presses E, or X (which sends E)
    pbs[p] = st.btn; prts[p] = st.rt;
    for (i = 0x6b; i <= 0x163; i += 4) *(DWORD *)(self + i) = p == 1 && (on_pad(2) || n - g_popen[1] < 400) && !kbmute ? g_nat[(i - 0x6b) / 4] : 0;      // player 2 on the keyboard: player 1 gets the keys only while his pad's menu button sends Esc (with player 2 out, nobody's map read that Esc: test 2026-12-23)         // action 0 = "not pressed" (0x00437ed0). Nobody on the keyboard: player 1 keeps the keys no pad button covers (Esc opens the menu)
    for (i = 0; i < A_N; i++) { g_act[p][i][0] = 2; ((BYTE *)g_act[p][i])[0x15] = av[i]; *(DWORD *)(self + g_aoff[i]) = (DWORD)g_act[p][i]; }
    dt = prev[p] ? (n - prev[p]) / 1000.0f : 0.0f; if (dt > 0.1f) dt = 0.1f; prev[p] = n;
    // the mouse deltas are global: swap in this player's stick for this call only. Same for the "window active" flag (it opens the pause menu); player 1 keeps that one.
    ox = *(float *)(eng + 0x9f3); oy = *(float *)(eng + 0x9f7);
    *(float *)(eng + 0x9f3) = look(st.rx) * 900.0f * dt; *(float *)(eng + 0x9f7) = -look(st.ry) * 600.0f * dt; if (p == 2 || g_held[0x46]) *(DWORD *)(eng + OFF_ENGINE_ACTIVE) = 1;
    r = o_tick(self, edx);
    *(float *)(eng + 0x9f3) = ox; *(float *)(eng + 0x9f7) = oy; *(DWORD *)(eng + OFF_ENGINE_ACTIVE) = act;
    if (p == 1) share_cheat(hero); return r;
}
static void pad_script(const char *a) {   // pad (player 2) or pad1 <lx> <ly> <rx> <ry> <buttons hex> <lt> <rt> <ms>, sticks in percent
    int lx = 0, ly = 0, rx = 0, ry = 0, lt = 0, rt = 0, p = 2; unsigned b = 0, ms = 500; if (*a == '1' && a[1] == ' ') { p = 1; a += 2; }
    sscanf_s(a, "%d %d %d %d %x %d %d %u", &lx, &ly, &rx, &ry, &b, &lt, &rt, &ms);
    g_script[p].lx = (short)(lx * 327); g_script[p].ly = (short)(ly * 327); g_script[p].rx = (short)(rx * 327); g_script[p].ry = (short)(ry * 327);
    g_script[p].btn = (WORD)b; g_script[p].lt = (BYTE)lt; g_script[p].rt = (BYTE)rt; g_scriptuntil[p] = (GetTickCount() + ms) | 1;
    logf("pad script of player %d L %d,%d R %d,%d btn %x trg %d,%d for %ums (p2 ticks so far %lu)", p, lx, ly, rx, ry, b, lt, rt, ms, g_p2ticks);
}
static void patch_pad(void) {
    if (R(VA_SLOT_CMTICK) != VA_FN_CMTICK || R(VA_SLOT_ANALOG) != 0x00438D90u + g_delta) { logf("pad: vtable slots unexpected, player 2 pad off"); return; }
    swap_ptr((void **)VA_IAT_XINPUT, hXgs, (void **)&o_xgs);
    swap_ptr((void **)VA_SLOT_ANALOG, hAna, (void **)&o_ana); swap_ptr((void **)VA_SLOT_CMTICK, hTick, (void **)&o_tick);
    logf("player 2 pad hooks installed");
}
static void patch_input(void) {
    patch_pad();
    swap_ptr((void **)VA_IAT_DI8CREATE, hDi8c, (void **)&o_di8c);
    swap_ptr((void **)VA_IAT_GETKBSTATE, hGks, (void **)&o_gks);
    logf("input hooks installed");
}
