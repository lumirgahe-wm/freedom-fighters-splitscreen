#include <ctype.h>
double __cdecl tan(double); double __cdecl atan(double);
typedef DWORD(__fastcall *TCX1)(DWORD, DWORD, DWORD);
// ---- commands that change game state (main thread only) --------------------------------------
#define VA_IAT_PEEK     (0x00676220u + g_delta)
#define VA_CTORFLAG     (0x006FFAA0u + g_delta)
#define VA_FN_ALLOC     (0x0041E290u + g_delta)  // cdecl alloc(size)
#define VA_FN_TEAMCTOR  (0x0059D330u + g_delta)  // thiscall ctor(hero, 0), object size 0x18
static DWORD g_mainthread;
static int g_lang = 1;                     // texts of the mod on screen: 1 = Spanish (default, owner 2026-12-23), 0 = English; "lang=es|en" in coop_options.txt, chosen in the setup or on the start menu
static const char *L(const char *en, const char *es) { return g_lang ? es : en; }
static wchar_t g_cmdpath[MAX_PATH];
static volatile LONG g_avs;
static const char *g_step = "idle";

static DWORD R(DWORD a) { DWORD v = 0; rd32(a, &v); return v; }
static float RF(DWORD a) { union { DWORD d; float f; } u; u.d = R(a); return u.f; }
#define VF(obj, off) R(R((DWORD)(obj)) + (off))
typedef DWORD(__fastcall *TC0)(DWORD, DWORD);
typedef DWORD(__fastcall *TC2)(DWORD, DWORD, DWORD, DWORD);
typedef DWORD(__fastcall *TC5)(DWORD, DWORD, DWORD, DWORD, DWORD, DWORD, DWORD);
static DWORD hero_of(int p); static void patch_options(void); static void patch_movie(void);
typedef void *(__cdecl *ALLOC)(DWORD);

static void write_dump(EXCEPTION_POINTERS *e);
static LONG CALLBACK veh(EXCEPTION_POINTERS *e) {
    MEMORY_BASIC_INFORMATION m; DWORD ip = e->ContextRecord->Eip, *sp, base = 0x00400000u + g_delta; int i, n;
    if (e->ExceptionRecord->ExceptionCode != EXCEPTION_ACCESS_VIOLATION &&
        e->ExceptionRecord->ExceptionCode != EXCEPTION_BREAKPOINT) return EXCEPTION_CONTINUE_SEARCH;
    // our own guarded reads fault on purpose: ignore addresses inside this DLL
    if (VirtualQuery((void *)ip, &m, sizeof m) && m.AllocationBase != NULL) {
        MEMORY_BASIC_INFORMATION me;
        VirtualQuery((void *)veh, &me, sizeof me);
        if (me.AllocationBase == m.AllocationBase) return EXCEPTION_CONTINUE_SEARCH;
    }
    if (InterlockedIncrement(&g_avs) > 12) return EXCEPTION_CONTINUE_SEARCH;
    logf("EXCEPTION %08lx at static %08lx (raw %08lx) access %lu addr %08lx step='%s' eax=%08lx ecx=%08lx esi=%08lx edi=%08lx",
         e->ExceptionRecord->ExceptionCode, ip - g_delta, ip,
         e->ExceptionRecord->NumberParameters > 1 ? (DWORD)e->ExceptionRecord->ExceptionInformation[0] : 0,
         e->ExceptionRecord->NumberParameters > 1 ? (DWORD)e->ExceptionRecord->ExceptionInformation[1] : 0,
         g_step, e->ContextRecord->Eax, e->ContextRecord->Ecx, e->ContextRecord->Esi, e->ContextRecord->Edi);
    sp = (DWORD *)e->ContextRecord->Esp;
    for (i = n = 0; i < 400 && n < 14; i++) {
        DWORD v = R((DWORD)(sp + i));
        if (v >= base + 0x1000 && v < base + 0x1000 + 2574008) { logf("   stack+%03x -> static %08lx", i * 4, v - g_delta); n++; }
    }
    if (ip - base < 0x00300000u) write_dump(e);
    return EXCEPTION_CONTINUE_SEARCH;
}

static int is_dead(DWORD h) { return (R(h + 0x417) >> 18) & 1; }
static void level_started(void); static void level_remember(void); static int sprites_forget(DWORD d); static void patch_rules2(void); static int g_fitviewon(void); static void saw(DWORD actor, DWORD heroid, int visible);
static void getpos(DWORD h, float *mat, float *pos) { ((TC2)VF(h, 0x80))(h, 0, (DWORD)mat, (DWORD)pos); }

static void dump(void) {
    DWORD ff = R(VA_G_FFGAME); int i;
    for (i = 1; i < 5; i++) {
        DWORD h = R(ff + OFF_HERO_TABLE + i * 4), b; float m[16], p[4] = {0};
        if (!h || R(h) != VA_VT_ZFFHERO) continue;
        b = R(h + 8); getpos(h, m, p);
        logf("hero[%d]=%08lx idx=%lu cam=%08lx base=%08lx flags=%08lx mesh(+6c)=%08lx pos=%.1f %.1f %.1f health=%.1f/%.1f input=%08lx +54=%08lx",
             i, h, R(h + 0x684), R(h + 0x676), b, R(b + 0x3c), R(b + 0x6c), p[0], p[1], p[2], RF(h + 0x7fb), RF(h + 0x7ff), R(h + 0x852), R(h + 0x54));
    }
}

static void dup_hero(void) {
    static const char name[] = "HeroP2";
    DWORD eng = R(VA_G_ENGINE), ff = R(VA_G_FFGAME), db = R(eng + 0x9b), gb = R(db + 8), h1, h2, base, pbase, parent, t;
    float mat[16], pos[4]; unsigned char ctor = 1;
    if (!ff || R(gb) != VA_VT_GEOMBUFFER) { logf("dup: no game/geombuffer"); return; }
    h1 = R(ff + OFF_HERO_TABLE + 4);
    if (!h1 || R(h1) != VA_VT_ZFFHERO) { logf("dup: no player 1 hero"); return; }
    if (R(ff + OFF_HERO_TABLE + 8)) { logf("dup: slot 2 already used"); return; }
    rdmem(VA_CTORFLAG, &ctor, 1);
    if (ctor || (((TC0)VF(gb, 0x30))(gb, 0) & 0xff)) { logf("dup: geom creation locked now (ctor=%d)", ctor); return; }
    base = R(h1 + 8); pbase = R(base + 0x50); parent = R(pbase + 0x54);
    logf("dup: h1=%08lx base=%08lx parent=%08lx parent vt=%08lx", h1, base, parent, R(parent) - g_delta);
    if (!parent) { logf("dup: no parent"); return; }
    g_step = "duplicate";
    h2 = ((TC5)VF(h1, 0x1b8))(h1, 0, parent, 0, (DWORD)name, 0, 1);
    logf("dup: h2=%08lx vt=%08lx", h2, h2 ? R(h2) - g_delta : 0);
    if (!h2 || R(h2) != VA_VT_ZFFHERO) { g_step = "idle"; return; }
    logf("dup: before fix h2 idx=%lu +54=%08lx +60e=%08lx +846=%08lx +84e=%08lx | h1 +54=%08lx +60e=%08lx +846=%08lx +84e=%08lx",
         R(h2 + 0x684), R(h2 + 0x54), R(h2 + 0x60e), R(h2 + 0x846), R(h2 + 0x84e),
         R(h1 + 0x54), R(h1 + 0x60e), R(h1 + 0x846), R(h1 + 0x84e));
    // same thing the hero's property loader (0x00590620) does: player index + per-hero team object
    g_step = "fields";
    *(DWORD *)(h2 + 0x684) = 2;
    if (!R(h2 + 0x54)) {
        t = (DWORD)((ALLOC)VA_FN_ALLOC)(0x18);
        if (!t) { logf("dup: alloc failed"); return; }
        ((TC2)VA_FN_TEAMCTOR)(t, 0, h2, 0);
        *(DWORD *)(h2 + 0x54) = t; *(DWORD *)(t + 8) = 4;
    }
    *(DWORD *)(h2 + 0x846) = R(h1 + 0x846);
    *(DWORD *)(h2 + 0x84e) = R(h1 + 0x84e);
    *(DWORD *)(h2 + 0x60e) = R(h1 + 0x60e);
    g_step = "position";
    rdmem(base, mat, 36); rdmem(base + 0x24, pos, 12); pos[0] += 100.0f;  // local matrix/pos, same parent
    ((TC2)VF(h2, 0x74))(h2, 0, (DWORD)mat, (DWORD)pos);
    g_step = "init";
    logf("dup: local pos %.1f %.1f %.1f; calling init (+0x1c8)", pos[0], pos[1], pos[2]);
    ((TC0)VF(h2, 0x1c8))(h2, 0);
    g_step = "after-init";
    logf("dup: init returned");
    dump();
}

// --- full player 2: own camera + a copy of the hero's whole group ---
static DWORD DB(void) { return R(R(VA_G_ENGINE) + 0x9b); }
typedef DWORD(__fastcall *TC1)(DWORD, DWORD, DWORD);
typedef DWORD(__fastcall *TC3)(DWORD, DWORD, DWORD, DWORD, DWORD);
static DWORD obj_of(DWORD id) { return id ? ((TC1)VF(DB(), 0x58))(DB(), 0, id) : 0; }
static DWORD id_of(DWORD o) { return ((TC1)VF(DB(), 0x4c))(DB(), 0, o); }
static DWORD globals(void) { return ((TC0)VF(DB(), 0x138))(DB(), 0); }
static DWORD gget(const char *n) { DWORD v = 0, g = globals(); ((TC2)VF(g, 0x88))(g, 0, (DWORD)n, (DWORD)&v); return v; }
static void gset(const char *n, DWORD id) { DWORD g = globals(); ((TC3)VF(g, 0x60))(g, 0, (DWORD)n, id, 0x10); }
static DWORD parent_of(DWORD o) { DWORD pb = R(R(o + 8) + 0x50); return pb ? R(pb + 0x54) : 0; }
static void describe(const char *tag, DWORD o) {
    char nm[48] = "<null>", cl[48] = "?"; DWORD b = R(o + 8), p = R(o + 4);
    if (p) { rdmem(p, nm, 47); nm[47] = 0; }
    p = R(R(o + 12)); if (p) { rdmem(p, cl, 47); cl[47] = 0; }
    logf("%s %08lx vt=%08lx name='%s' class='%s' flags=%08lx local=%.1f %.1f %.1f", tag, o, R(o) - g_delta, nm, cl, R(b + 0x3c), RF(b + 0x24), RF(b + 0x28), RF(b + 0x2c));
}
static void chain(const char *tag, DWORD o) { int i; for (i = 0; o && i < 8; i++, o = parent_of(o)) describe(tag, o); }
static DWORD children(DWORD grp, int log) {  // returns the ZFFHERO child, if any
    DWORD b, h = 0; int i = 0;
    for (b = R(grp + 0x50); b && i < 40; b = R(b + 0x60), i++) { DWORD o = R(b + 0x54); if (!o) continue; if (log) describe("   child", o); if (R(o) == VA_VT_ZFFHERO) h = o; }
    return h;
}
#define VA_G_MEM (0x0070038Cu + g_delta)   // ref manager: vf +0xcc = event id -> pointer
#define OFF_INPUTS 0x2C2Du                 // ffgame: per-player control object [0..3]
static void rtti(DWORD o, char *out, int n) {  // MSVC RTTI class name
    DWORD col = R(R(o) - 4), td = col ? R(col + 12) : 0; out[0] = '?'; out[1] = 0;
    if (td) { rdmem(td + 8, out, n - 1); out[n - 1] = 0; }
}
static DWORD events(const char *tag, DWORD o, DWORD want_vt) {  // lists the geom's events; returns the one with vtable want_vt
    DWORD it[4] = {0}, h = R(o + 0x10), lst = h ? R(h + 8) : 0, mem = R(VA_G_MEM), id, hit = 0; int i;
    if (!lst) { logf("%s %08lx: no events", tag, o); return 0; }
    ((TC1)VF(lst, 0x4c))(lst, 0, (DWORD)it);
    id = ((TC1)VF(lst, 0x5c))(lst, 0, (DWORD)it);
    for (i = 0; it[0] && i < 40; i++) {
        DWORD e = ((TC1)VF(mem, 0xcc))(mem, 0, id); char nm[64];
        if (e) { rtti(e, nm, sizeof nm); logf("%s %08lx: event %08lx id=%08lx vt=%08lx %s owner=%08lx", tag, o, e, id, R(e) - g_delta, nm, R(e + 0x44)); if (want_vt && R(e) == want_vt) hit = e; }
        id = ((TC1)VF(lst, 0x5c))(lst, 0, (DWORD)it);
    }
    return hit;
}
static void inputs(const char *tag) {
    DWORD ff = R(VA_G_FFGAME); logf("%s inputs: [0]=%08lx [1]=%08lx [2]=%08lx [3]=%08lx", tag, R(ff + OFF_INPUTS), R(ff + OFF_INPUTS + 4), R(ff + OFF_INPUTS + 8), R(ff + OFF_INPUTS + 12));
}
static void show_events(void) {
    DWORD h1 = R(R(VA_G_FFGAME) + OFF_HERO_TABLE + 4), in1, cam; char nm[64]; if (!h1) return;
    in1 = R(h1 + 0x852); rtti(in1, nm, sizeof nm);
    logf("input1 %08lx vt=%08lx %s owner=%08lx index(+22db)=%lu hero(+1d0b)=%08lx", in1, R(in1) - g_delta, nm, R(in1 + 0x44), R(in1 + 0x22db), R(in1 + 0x1d0b));
    if (R(in1 + 0x44) > 0x10000 && R(R(in1 + 0x44)) > g_delta + 0x400000) describe("input1 owner", R(in1 + 0x44));
    inputs("now"); events("hero", h1, 0); events("group", parent_of(h1), 0);
    cam = obj_of(R(h1 + 0x676)); if (cam) events("cam", cam, 0);
}
static void show_tree(void) {
    DWORD h1 = R(R(VA_G_FFGAME) + OFF_HERO_TABLE + 4), cam; if (!h1) return;
    chain("hero", h1); children(parent_of(h1), 1);
    cam = obj_of(R(h1 + 0x676)); if (cam) chain("cam", cam);
    logf("globals MainCamera=%08lx MainCamera2=%08lx HitmanGround=%08lx HitmanGround2=%08lx", gget("MainCamera"), gget("MainCamera2"), gget("HitmanGround"), gget("HitmanGround2"));
}
// ZGameOSD has no copy method (vtable +0x10 is a debug-break stub). Do what its loader 0x0059a6e0 does:
// two ints (+0x85, player index +0x22db) and registration in the per-player table.
#define VA_VT_GAMEOSD (0x006AD5ACu + g_delta)
#define VA_FN_STUB    (0x006368B0u + g_delta)
static DWORD g_newosd;
static DWORD __fastcall osd_copy(DWORD self, DWORD edx, DWORD src) {
    (void)edx;
    *(DWORD *)(self + 0x85) = R(src + 0x85); *(DWORD *)(self + 0x22db) = 1;
    *(DWORD *)(R(VA_G_FFGAME) + OFF_INPUTS + 4) = self; g_newosd = self;
    logf("osd_copy: new %08lx from %08lx (owner %08lx)", self, src, R(self + 0x44));
    return 0;
}
// Per-frame HUD method (+0x3c, 0x00599040): skipped for player 2 while he has no draw object.
#define VA_FN_OSDTICK (0x00599040u + g_delta)
static DWORD __fastcall osd_tick(DWORD self, DWORD edx) { return self == g_newosd && !R(self + 0x1d0f) ? 0 : ((TC0)VA_FN_OSDTICK)(self, edx); }
static int patch_osd_tick(void) {
    DWORD *slot = (DWORD *)(VA_VT_GAMEOSD + 0x3c), old;
    if (*slot == (DWORD)osd_tick) return 1;
    if (*slot != VA_FN_OSDTICK || !VirtualProtect(slot, 4, PAGE_READWRITE, &old)) { logf("osd tick slot unexpected"); return 0; }
    *slot = (DWORD)osd_tick; VirtualProtect(slot, 4, old, &old); return 1;
}
static int patch_osd_copy(void) {
    DWORD *slot = (DWORD *)(VA_VT_GAMEOSD + 0x10), old;
    if (*slot == (DWORD)osd_copy) return 1;
    if (*slot != VA_FN_STUB || !VirtualProtect(slot, 4, PAGE_READWRITE, &old)) { logf("osd vtable slot unexpected"); return 0; }
    *slot = (DWORD)osd_copy; VirtualProtect(slot, 4, old, &old); return 1;
}
#define VA_VT_FFCAM1 (0x006B4BE8u + g_delta)
#define VA_VT_MCC    (0x0069C4B0u + g_delta)
// The main camera only copies a "follow camera" (event ZFFCamera1, hero id at +0x368). Give player 2 his own,
// and push it on his MainCameraControl's force-camera stack so it is the one copied. Returns the new camera object.
static DWORD follow_cam(DWORD h1, DWORD h2, DWORD cam2) {
    static const char nFc[] = "FFCamera1P2";
    DWORD fc = R(h1 + 0x84e), fc2, e1, e2, mcc;
    if (!fc) { logf("follow: hero 1 has none"); return 0; }
    g_step = "dup follow cam";
    fc2 = ((TC5)VF(fc, 0x1b8))(fc, 0, parent_of(fc), 0, (DWORD)nFc, 0, 1);
    if (!fc2) { logf("follow: copy failed"); return fc; }
    e1 = ((TCX1)VF(fc, 0x100))(fc, 0, (DWORD)"FFCamera1"); e2 = ((TCX1)VF(fc2, 0x100))(fc2, 0, (DWORD)"FFCamera1");
    mcc = ((TCX1)VF(cam2, 0x100))(cam2, 0, (DWORD)"MainCameraControl");
    logf("follow: obj %08lx ev %08lx -> obj %08lx ev %08lx; mcc2 %08lx", fc, e1, fc2, e2, mcc);
    if (!e1 || !e2 || e1 == e2 || R(e2) != VA_VT_FFCAM1 || !mcc || R(mcc) != VA_VT_MCC) { logf("follow: unexpected events"); return fc; }
    *(DWORD *)(e2 + 0x368) = id_of(h2);
    g_step = "init follow cam"; ((TC0)VF(fc2, 0x1c8))(fc2, 0);
    logf("follow: ev2 hero id %08lx (hero 2 %08lx), enabled %lu vs %lu", R(e2 + 0x368), id_of(h2), R(e2 + 0x5a) & 0xff, R(e1 + 0x5a) & 0xff);
    *(DWORD *)(e2 + 0x368) = id_of(h2);
    *(DWORD *)(mcc + 0x48) = id_of(h2);
    g_step = "force cam"; ((TC2)VF(mcc, 0x44))(mcc, 0, R(mcc + 0x90) & 0xffff, id_of(fc2));
    return fc2;
}
// What draws the HUD: geom 'Bitmaps' (ZOnScreenDisplay), player number at +0x360. Its init registers the global
// "ObjectDrawOSD<n>" and attaches itself to the camera of the hero found under "HitmanGround<n>" (0x005a6230).
// The hero's init2 then links it to his ZGameOSD by itself (0x00598eb0). Firing and the inventory wheel need it.
#define VA_VT_ONSCREEN (0x006AF26Cu + g_delta)
static void draw_osd2(DWORD h1, DWORD h2, DWORD cam2) {
    static const char nD[] = "Bitmaps2";
    DWORD osd1 = R(h1 + 0x852), d1 = osd1 ? R(osd1 + 0x1d0f) : 0, d2;
    if (!d1 || R(d1) != VA_VT_ONSCREEN) { logf("hud: player 1 has no draw object"); return; }
    if (!R(h2 + 0x676)) { *(DWORD *)(h2 + 0x676) = id_of(cam2); }
    logf("hud: hero 2 camera id %08lx (cam2 %08lx), global HitmanGround %08lx hero 1 %08lx", R(h2 + 0x676), id_of(cam2), gget("HitmanGround"), id_of(h1));
    gset("HitmanGround2", id_of(h2));
    g_step = "dup draw osd"; d2 = ((TC5)VF(d1, 0x1b8))(d1, 0, parent_of(d1), 0, (DWORD)nD, 0, 1);
    if (!d2 || R(d2) != VA_VT_ONSCREEN) { logf("hud: copy failed"); return; }
    {   // the copy does not carry the loaded properties: same plain 4-byte fields the property loader 0x005a6660 reads
        static const WORD rg[][2] = { {0x18, 0x2cc}, {0x308, 0x350}, {0x3d4, 0x424}, {0x52c, 0x538} }; int i; DWORD o;
        for (i = 0; i < 4; i++) for (o = rg[i][0]; o <= rg[i][1]; o += 4) *(DWORD *)(d2 + o) = R(d1 + o);
    }
    *(DWORD *)(d2 + 0x360) = 2;
    g_step = "init draw osd"; ((TC0)VF(d2, 0x1c8))(d2, 0);
    logf("hud: after init: flags %08lx, widgets %08lx (player 1 %08lx)", R(R(d2 + 8) + 0x3c), R(d2 + 0x438), R(d1 + 0x438));
    if (!R(d2 + 0x438)) { g_step = "draw osd init2"; ((TC0)VF(d2, 0x158))(d2, 0); logf("hud: init2 by hand, widgets %08lx", R(d2 + 0x438)); }   // same skip as the hero's init2
    logf("hud: draw object %08lx -> %08lx, globals %08lx %08lx", d1, d2, gget("ObjectDrawOSD"), gget("ObjectDrawOSD2"));
}
// Give hero 2 what hero 1 carries, with the game's own message. (Not proven to be needed for walking: the walking failure was a spawn point inside scenery.)
typedef DWORD(__fastcall *TC4)(DWORD, DWORD, DWORD, DWORD, DWORD, DWORD);
typedef DWORD(__fastcall *TC3)(DWORD, DWORD, DWORD, DWORD, DWORD);
static const char *item_name(DWORD item) { DWORD t = item ? ((TC0)VF(item, 0x2e8))(item, 0) : 0; return t && R(t + 4) ? (const char *)R(t + 4) : NULL; }
static int item_ids(DWORD h, DWORD *ids, int max) {
    DWORD inv = ((TC0)VF(h, 0x464))(h, 0), list = inv ? ((TC0)VF(inv, 0xa0))(inv, 0) : 0, it[4] = {0}, id; int n = 0;
    if (!list) return 0;
    ((TCX1)VF(list, 0x48))(list, 0, (DWORD)it); id = ((TCX1)VF(list, 0x58))(list, 0, (DWORD)it);
    while (it[0] && n < max) { ids[n++] = id; id = ((TCX1)VF(list, 0x58))(list, 0, (DWORD)it); }
    return n;
}
static int has_item(DWORD h, const char *name) {
    DWORD ids[32]; int i, n = item_ids(h, ids, 32);
    for (i = 0; i < n; i++) { const char *s = item_name(obj_of(ids[i])); if (s && !_stricmp(s, name)) return 1; }
    return 0;
}
static void show_items(void) {
    DWORD p, ids[32], h, o; int i, n;
    for (p = 1; p <= 2; p++) {
        h = R(R(VA_G_FFGAME) + OFF_HERO_TABLE + 4 * p); if (!h) continue; n = item_ids(h, ids, 32);
        for (i = 0; i < n; i++) {
            const char *s; int w; o = obj_of(ids[i]); s = item_name(o); w = (((TCX1)VF(o, 0x1e0))(o, 0, 0x1007d2) & 0xff) != 0;
            logf("item P%lu %d: '%s' vt %08lx weapon %d loaded %ld ammo count %ld", p, i, s ? s : "-", R(o) - g_delta, w, w ? (long)((TC0)VF(o, 0x35c))(o, 0) : -1L, R(o) - g_delta == 0x687CB0u ? (long)R(o + 0x8e) : -1L);
        }
    }
}
// A throwable weapon with nothing loaded and no ammo of its kind: the game keeps it in the list and the HUD shows it at 0.
static int throw_empty(DWORD h, DWORD o, const char *s) {
    DWORD ids[40], q; int i, n; const char *am = !_stricmp(s, "FragGrenade") ? "AmmoGrenade_01" : !_stricmp(s, "Molotov") ? "Molotov" : NULL, *t;
    if (!am || R(o) == 0x00687CB0u + g_delta || R(o + 0xba)) return 0;
    n = item_ids(h, ids, 40); for (i = 0; i < n; i++) { q = obj_of(ids[i]); if (q && R(q) == 0x00687CB0u + g_delta && R(q + 0x8e) && (t = item_name(q)) != NULL && !_stricmp(t, am)) return 0; }
    return 1;
}
// Next item in hand, without the inventory wheel (the wheel lives in HUD windows player 2 does not have).
// The engine stops with a breakpoint (0x0046775f) when a hand change starts while another action runs (action manager hero +0x1ce, running action at its +4).
static int hero_busy(DWORD h) { DWORD m = 0, a = 1; return !rdmem(h + 0x1ce, &m, 4) || !m || !rdmem(m + 4, &a, 4) || a || ((TC0)VF(h, 0x3f0))(h, 0); }
static DWORD g_handat[3];                   // hand change of player 1 or 2 that waits until he is free
static void next_item(DWORD h) {
    DWORD ids[32], hand = ((TC0)VF(h, 0x504))(h, 0), id; int i, k, n = item_ids(h, ids, 32), cur = -1; const char *s;
    if (n < 2 || hero_busy(h)) return;   // busy with another action
    for (i = 0; i < n; i++) if (obj_of(ids[i]) == hand) cur = i;
    for (k = 1; k <= n; k++) {
        id = ids[(cur + k + n) % n]; s = item_name(obj_of(id));
        if (!s || !strncmp(s, "Ammo", 4) || obj_of(id) == hand) continue;
        if (R(obj_of(id)) == 0x00687CB0u + g_delta || throw_empty(h, obj_of(id), s)) continue;   // ammo called like its weapon ('Molotov'), or nothing left to throw
        { const char *c = item_name(hand); if (c && !_stricmp(c, s)) continue; }   // a second stack of the same thing
        logf("next item: '%s'", s); ((TCX1)VF(h, 0x480))(h, 0, id); return;
    }
}
// --- inventory snapshot: names plus exact bullets (weapon +0xba loaded, ammo +0x8e count) ---
#define VA_VT_AMMO (0x00687CB0u + g_delta)
typedef struct { char name[40]; int kind; DWORD val; } INVIT;      // kind 0 plain, 1 weapon (loaded), 2 ammo (count)
typedef struct { int n, hand; INVIT it[40]; } INVSET;
static INVSET g_inv1, g_inv2, g_invt;       // g_inv2: player 2's own things, kept between maps
static int item_kind(DWORD o) { return R(o) == VA_VT_AMMO ? 2 : (((TCX1)VF(o, 0x1e0))(o, 0, 0x1007d2) & 0xff) ? 1 : 0; }
static void inv_snap(DWORD h, INVSET *to) {
    DWORD ids[40], o, hand = ((TC0)VF(h, 0x504))(h, 0); int i, n = item_ids(h, ids, 40); const char *s; INVIT *t;
    g_invt.n = 0; g_invt.hand = -1;
    for (i = 0; i < n; i++) {
        o = obj_of(ids[i]); s = o ? item_name(o) : NULL; if (!s) continue;
        if (item_kind(o) == 2 && !R(o + 0x8e)) continue;      // empty ammo is nothing
        t = &g_invt.it[g_invt.n]; strncpy_s(t->name, sizeof t->name, s, _TRUNCATE); t->kind = item_kind(o);
        t->val = t->kind == 2 ? R(o + 0x8e) : t->kind == 1 ? R(o + 0xba) : 0; if (o == hand) g_invt.hand = g_invt.n; g_invt.n++;
    }
    if (to != &g_invt) memcpy(to, &g_invt, sizeof g_invt);
}
static int name_count(DWORD h, const char *name) {
    DWORD ids[40]; int i, c = 0, n = item_ids(h, ids, 40);
    for (i = 0; i < n; i++) { const char *s = item_name(obj_of(ids[i])); if (s && !_stricmp(s, name)) c++; }
    return c;
}
static void put_in_hand(DWORD h2, const INVSET *v);
static void restore_items(DWORD h2, const INVSET *v) {   // adds what is missing, sets the bullets, puts the same thing in the hand
    static const char nMsg[] = "MSG_GIVEITEM", nFile[] = "coop"; DWORD db = DB(), msg, ids[40], o, ghost[8]; int ng = 0, pass, i, k, n, want, used[40] = {0}; const char *s;
    msg = ((TC4)VF(db, 0x114))(db, 0, (DWORD)nMsg, 0, (DWORD)nFile, 1) & 0xffff;
    for (pass = 0; pass < 2; pass++) for (i = 0; i < v->n; i++) {      // ammo last: weapons bring some of their own
        if ((v->it[i].kind == 2) != (pass == 1)) continue;
        for (want = 0, k = 0; k <= i; k++) if (!_stricmp(v->it[k].name, v->it[i].name)) want++;
        if (name_count(h2, v->it[i].name) < want) ((TC3)VF(h2, 0x128))(h2, 0, msg, (DWORD)v->it[i].name, 0);
    }
    n = item_ids(h2, ids, 40);
    for (i = 0; i < n; i++) {
        o = obj_of(ids[i]); s = o ? item_name(o) : NULL; if (!s || !item_kind(o)) continue;
        for (k = 0; k < v->n; k++) if (!used[k] && !_stricmp(v->it[k].name, s)) break;
        if (k < v->n) used[k] = 1;
        if (item_kind(o) == 2) { if (k < v->n) *(DWORD *)(o + 0x8e) = v->it[k].val; else if (ng < 8) ghost[ng++] = ids[i]; } else if (k < v->n) *(DWORD *)(o + 0xba) = v->it[k].val;
    }
    if (ng) {                                                          // ammo he does not own (it came with the copy of the hero's group): take it out, or the HUD shows grenades and molotovs at 0
        static const char nRem[] = "MSG_REMOVEITEMFROMINVENTORY"; DWORD rem = ((TC4)VF(db, 0x114))(db, 0, (DWORD)nRem, 0, (DWORD)nFile, 3) & 0xffff;
        for (i = 0; i < ng; i++) { s = item_name(obj_of(ghost[i])); logf("items: '%s' ammo he does not own, taken out", s ? s : "-"); ((TC3)VF(h2, 0x130))(h2, 0, h2, rem, ghost[i]); }
        n = item_ids(h2, ids, 40);
    }
    put_in_hand(h2, v);
}
static INVSET g_handv[3];                   // what he should hold: the snapshot itself goes on changing while he waits
static void put_in_hand(DWORD h2, const INVSET *v) {
    DWORD ids[40], p = R(h2 + 0x684) == 2 ? 2 : 1; int i, n = item_ids(h2, ids, 40); const char *s;
    if (hero_busy(h2)) { if (!g_handat[p]) { g_handv[p] = *v; g_handat[p] = GetTickCount() | 1; logf("hand: player %lu is busy, his weapon waits", p); } return; }
    if (g_handat[p]) { g_handat[p] = 0; logf("hand: player %lu is free now", p); }
    s = item_name(((TC0)VF(h2, 0x504))(h2, 0)); if (v->hand >= 0 && (!s || _stricmp(s, v->it[v->hand].name))) for (i = 0; i < n; i++) { s = item_name(obj_of(ids[i])); if (s && !_stricmp(s, v->it[v->hand].name)) { ((TCX1)VF(h2, 0x480))(h2, 0, ids[i]); break; } }
}
static int in_level(const char *code);
static int g_restart;
static char g_startscene[96]; static void scene_name(char *b);
static void level_gifts(DWORD h1) {        // at a level start player 2 also gets the mission things player 1 carries and he does not (C4, binoculars, first aid, the wrench); weapons and ammo only in C05A
    static INVSET now; int i, k; char b[300]; int n = 0; if (g_restart) return; inv_snap(h1, &now); b[0] = 0;
    for (i = 0; i < now.n; i++) {
        if (now.it[i].kind && _stricmp(now.it[i].name, "MonkeyWrench")) continue;
        for (k = 0; k < g_inv2.n; k++) if (!_stricmp(g_inv2.it[k].name, now.it[i].name) && g_inv2.it[k].kind == now.it[i].kind) break;
        if (k < g_inv2.n || g_inv2.n >= 40) continue;
        g_inv2.it[g_inv2.n++] = now.it[i]; if (n < 240) n += sprintf_s(b + n, sizeof b - n, " %s", now.it[i].name);
    }
    logf("items: new for player 2, player 1 carries it:%s", n ? b : " nothing");
}
// Owner, 2026-12-19 (evening, replaces "same weapons at every new level"): only in Tatarin's level (C05A) player 2 gets player 1's weapons; in the rest of the game he keeps and collects his own.
// He gets the weapons and ammo he lacks and the larger of the two ammo counts; nothing of his own is taken, and player 1 gets nothing.
static int add_weapons(INVSET *to, const INVSET *from) {
    int i, k, nth, seen, n = 0;
    for (i = 0; i < from->n; i++) {
        const INVIT *t = &from->it[i]; if (!t->kind) continue;
        for (nth = 0, k = 0; k < i; k++) if (from->it[k].kind == t->kind && !_stricmp(from->it[k].name, t->name)) nth++;
        for (seen = 0, k = 0; k < to->n; k++) if (to->it[k].kind == t->kind && !_stricmp(to->it[k].name, t->name) && seen++ == nth) break;
        if (k == to->n) { if (to->n >= 40) continue; to->it[to->n++] = *t; n++; } else if (t->kind == 2 && to->it[k].val < t->val) { to->it[k].val = t->val; n++; }
    }
    return n;
}
static void same_weapons(DWORD h1) {
    static INVSET one; int n; if (g_restart || !in_level("C05A")) return;
    inv_snap(h1, &one); n = add_weapons(&g_inv2, &one); logf("weapons: C05A, player 2 gets player 1's, %d changes (%d things)", n, g_inv2.n);
}
static int from_c08(void) { return strstr(g_startscene, "FF-C08A") || strstr(g_startscene, "FF-C08B") || strstr(g_startscene, "FF-C08C"); }   // the map before this one
// KEEP-BEGIN: player 2's things in a file of our own next to the game copy, one set per level number, so closing the game does not lose them. The game's saves are not touched.
static INVSET g_keep[10]; static int g_keeplevel; static DWORD g_keepat; static wchar_t g_cmdpath[MAX_PATH];
static int level_no(const char *s) { const char *p = strstr(s, "FF-C0"); return p && p[5] >= '1' && p[5] <= '9' ? p[5] - '0' : 0; }
static void keep_path(wchar_t *out, const wchar_t *end) { wchar_t *e; wcscpy_s(out, MAX_PATH, g_cmdpath); e = wcsrchr(out, L'\\'); if (e) e[1] = 0; wcscat_s(out, MAX_PATH, GetEnvironmentVariableW(L"FFCOOP_DEAF", NULL, 0) ? L"coop_player2_test" : L"coop_player2"); wcscat_s(out, MAX_PATH, end); }
static void keep_write(void) {                                          // a new file first, then it takes the old one's place: a crash in between loses nothing
    static char b[32768]; wchar_t p[MAX_PATH], t[MAX_PATH]; int l, i, n = 0, ok; DWORD w = 0; HANDLE f;
    for (l = 1; l < 10; l++) { if (g_keep[l].n <= 0) continue; n += sprintf_s(b + n, sizeof b - n, "level %d %d %d\r\n", l, g_keep[l].n, g_keep[l].hand); for (i = 0; i < g_keep[l].n; i++) n += sprintf_s(b + n, sizeof b - n, "%d %lu %s\r\n", g_keep[l].it[i].kind, g_keep[l].it[i].val, g_keep[l].it[i].name); }
    keep_path(p, L".txt"); keep_path(t, L".new"); f = CreateFileW(t, GENERIC_WRITE, 0, NULL, CREATE_ALWAYS, 0, NULL); if (f == INVALID_HANDLE_VALUE) return;
    ok = WriteFile(f, b, (DWORD)n, &w, NULL) && w == (DWORD)n; CloseHandle(f); if (ok) MoveFileExW(t, p, MOVEFILE_REPLACE_EXISTING);
}
static int keep_read(void) {                                            // anything odd in the file: that level is left out
    static char b[32768]; static INVSET v; wchar_t p[MAX_PATH]; DWORD got = 0; HANDLE f; char *q, *e; int l = 0, want = 0, sets = 0;
    memset(g_keep, 0, sizeof g_keep); keep_path(p, L".txt"); f = CreateFileW(p, GENERIC_READ, FILE_SHARE_READ, NULL, OPEN_EXISTING, 0, NULL); if (f == INVALID_HANDLE_VALUE) return 0;
    if (!ReadFile(f, b, sizeof b - 1, &got, NULL)) got = 0; CloseHandle(f); b[got] = 0;
    for (q = b; *q; q = e) {
        int k, at = 0; DWORD val; e = q + strcspn(q, "\r\n"); while (*e == '\r' || *e == '\n') *e++ = 0;
        if (!strncmp(q, "level ", 6)) { memset(&v, 0, sizeof v); if (sscanf_s(q + 6, "%d %d %d", &l, &want, &v.hand) != 3 || l < 1 || l > 9 || want < 1 || want > 40 || v.hand < -1 || v.hand >= want) l = 0; continue; }
        if (!l) continue;
        if (sscanf_s(q, "%d %lu %n", &k, &val, &at) != 2 || !at || k < 0 || k > 2 || val > 9999 || !q[at] || strlen(q + at) > 39) { l = 0; continue; }
        strcpy_s(v.it[v.n].name, 40, q + at); v.it[v.n].kind = k; v.it[v.n].val = val; if (++v.n == want) { g_keep[l] = v; sets++; l = 0; }
    }
    return sets;
}
static void keep_now(int force) {                                       // player 2's newest things under the level he is in; every 5 s at most, and only if something changed
    DWORD n = GetTickCount(); if (!g_keeplevel || g_inv2.n <= 0 || (!force && n - g_keepat < 5000)) return; g_keepat = n;
    if (g_keep[g_keeplevel].n == g_inv2.n && !memcmp(&g_keep[g_keeplevel], &g_inv2, sizeof(int) * 2 + sizeof(INVIT) * g_inv2.n)) return;
    g_keep[g_keeplevel] = g_inv2; keep_write();
}
static void keep_load(int level) {                                      // first level after the game was started: his things of this level, or of the one before
    int sets = keep_read(), l = level; if (!level) return; if (!g_keep[l].n && l > 1) l--;
    if (g_keep[l].n) { g_inv2 = g_keep[l]; logf("items: player 2's %d things of level %d from the file (%d levels in it)", g_inv2.n, l, sets); } else logf("items: nothing kept for player 2 in level %d (%d levels in the file)", level, sets);
}
// KEEP-END
static int few_things(DWORD h) { static INVSET v; inv_snap(h, &v); return v.n <= 5; }     // C08A just took player 1's things (3 left on the first arrival, 14 when he came back)
static void give_items(DWORD h1, DWORD h2) {
    int mine; char now[96]; int first = !g_startscene[0], empty; level_started(); scene_name(now); g_keeplevel = level_no(now);
    empty = in_level("C01A") || (in_level("C08A") && !g_restart && !from_c08() && few_things(h1)); if (first) { if (empty) keep_read(); else if (!g_inv2.n) keep_load(g_keeplevel); } if (empty) g_inv2.n = 0;       // first level: a new game, nothing from an older one; C08A takes everything away, from player 2 as well (owner, 2026-12-19), but not when he comes back to it from C08B or C08C
    mine = g_inv2.n > 0;
    if (!mine) inv_snap(h1, &g_inv2); else { level_gifts(h1); same_weapons(h1); }
    logf("items: player 2 gets %s (%d things)", mine ? "the inventory from the last map" : "a copy of player 1's", g_inv2.n);
    restore_items(h2, &g_inv2); level_remember(); keep_now(1);
}
static DWORD count_items(DWORD h) {
    DWORD inv = ((TC0)VF(h, 0x464))(h, 0), list = inv ? ((TC0)VF(inv, 0xa0))(inv, 0) : 0, it[4] = {0}, n = 0;
    if (!list) return 0;
    ((TCX1)VF(list, 0x48))(list, 0, (DWORD)it); ((TCX1)VF(list, 0x58))(list, 0, (DWORD)it);
    while (it[0] && n < 99) { n++; ((TCX1)VF(list, 0x58))(list, 0, (DWORD)it); }
    return n;
}
static void osd_info(void) {
    DWORD ff = R(VA_G_FFGAME), i, o, d, n, q; char nm[96]; int k;
    for (i = 0; i < 2; i++) {
        o = R(ff + OFF_INPUTS + 4 * i); if (!o) continue; d = R(o + 0x1d0f);
        logf("osd%lu %08lx hero %08lx draw(+1d0f) %08lx +22d7 %08lx -> %08lx", i + 1, o, R(o + 0x1d0b), d, R(o + 0x22d7), R(o + 0x22d7) ? R(R(o + 0x22d7)) : 0);
        if (!d) continue;
        rtti(d, nm, sizeof nm); logf("   draw vt %08lx %s name '%s' +300=%lx +8bf=%lu copy fn(+10) %08lx dup(+1b8) %08lx", R(d) - g_delta, nm, R(d + 4) ? (char *)R(d + 4) : "-", R(d + 0x300), R(d + 0x8bf), VF(d, 0x10) - g_delta, VF(d, 0x1b8) - g_delta);
        for (k = 0, q = d; q && k < 8; k++) { n = R(q + 8) ? R(R(q + 8) + 0x50) : 0; q = n ? R(n + 0x54) : 0; if (q) { rtti(q, nm, sizeof nm); logf("   parent %d: %08lx vt %08lx %s name '%s'", k, q, R(q) - g_delta, nm, R(q + 4) ? (char *)R(q + 4) : "-"); } }
    }
}
static float F(DWORD a) { float f = 0; rdmem(a, &f, 4); return f; }
static void show_hands(void) {
    DWORD ff = R(VA_G_FFGAME), i, h, k; char b[400]; int o;
    for (i = 1; i <= 2; i++) {
        const char *s; DWORD an;
        h = R(ff + OFF_HERO_TABLE + 4 * i); if (!h) continue;
        s = item_name(((TC0)VF(h, 0x504))(h, 0)); an = R(h + 0x18);
        logf("hands P%lu: hand '%s' items %lu action(+3f0) %lx +3b0 %lx +438 %lu move %.2f %.2f %.2f lock(+3e8) %lx anims(+18) %08lx", i, s ? s : "-", count_items(h),
            ((TC0)VF(h, 0x3f0))(h, 0), ((TC0)VF(h, 0x3b0))(h, 0), ((TC0)VF(h, 0x438))(h, 0) & 0xff, F(h + 0x65d), F(h + 0x661), F(h + 0x665), R(h + 0x3e8), an);
        for (o = 0, k = 0; k < 5; k++) { DWORD c = R(h + 0x1c) + k * 24; o += sprintf_s(b + o, sizeof b - o, " [%lu] t=%.2f fl=%lx w=%.2f,%.2f a=%08lx", k, F(c), R(c + 4), F(c + 8), F(c + 12), R(c + 20)); }
        logf("   chan%s", b);
        { DWORD w = ((TC0)VF(h, 0x504))(h, 0); if (w && (((TCX1)VF(w, 0x1e0))(w, 0, 0x1007d2) & 0xff)) logf("   weapon P%lu: loaded(+35c) %lu", i, ((TC0)VF(w, 0x35c))(w, 0)); }
    }
}
static float g_off[3] = {0.0f, 0.0f, 0.0f};   // where hero 2 appears, relative to hero 1 (command "off x y z")
static void vis_register(DWORD h2); static void patch_herotick(void);
// The game holds 32 squads of 0xf4 bytes (ffgame +0xd91, count +0xd8d). The check for "full" is only made for soldiers: a hero just takes the next one. The fortress C08E has 32, so player 2
// got number 33, on top of the fields after the table (+0x2c11: the actor tracker and others), and the count said 33 (found 2026-12-19). With a full table his squad lives in our own memory
static BYTE g_squadmem[3 * 0xf4], g_squadkeep[0xf4]; static int g_squadfull;
static void squad_before(DWORD ff) { DWORD n = R(ff + 0xd8d); g_squadfull = n >= 32; logf("squads: %lu of 32 before player 2", n); if (g_squadfull) { memcpy(g_squadkeep, (void *)(ff + 0xd91 + 31 * 0xf4), 0xf4); *(DWORD *)(ff + 0xd8d) = 31; } }
static void squad_after(DWORD ff, DWORD h2) {
    DWORD last = ff + 0xd91 + 31 * 0xf4, own; if (!g_squadfull) return; g_squadfull = 0;
    own = (DWORD)g_squadmem; while ((int)(own - ff - 0xd91) % 0xf4) own++;                  // the game saves a squad as (address - table) / 0xf4
    if (R(h2 + 0x64f) == last) { memcpy((void *)own, (void *)last, 0xf4); *(DWORD *)(h2 + 0x64f) = own; } else logf("squads: player 2 did not take the last one (%08lx)", R(h2 + 0x64f));
    memcpy((void *)last, g_squadkeep, 0xf4); *(DWORD *)(ff + 0xd8d) = 32; logf("squads: the table is full, player 2 has his own at %08lx", own);
}
static void dup_full(void) {
    static const char nCam[] = "MainCameraP2", nGrp[] = "HeroP2";
    DWORD ff = R(VA_G_FFGAME), h1 = ff ? R(ff + OFF_HERO_TABLE + 4) : 0, cam, cam2, grp, gp, newgrp, h2, t, id1, gb = R(DB() + 8), b; float m[9], p[3];
    unsigned char ctor = 1;
    if (!h1 || R(h1) != VA_VT_ZFFHERO || R(ff + OFF_HERO_TABLE + 8)) { logf("dup2: no hero 1 or slot 2 used"); return; }
    rdmem(VA_CTORFLAG, &ctor, 1);
    if (ctor || (((TC0)VF(gb, 0x30))(gb, 0) & 0xff)) { logf("dup2: creation locked"); return; }
    id1 = R(h1 + 0x676); cam = obj_of(id1); grp = parent_of(h1); gp = grp ? parent_of(grp) : 0;
    if (!cam || !grp || !gp) { logf("dup2: missing cam/grp/gp %08lx %08lx %08lx", cam, grp, gp); return; }
    show_tree();
    g_step = "dup camera";
    cam2 = ((TC5)VF(cam, 0x1b8))(cam, 0, parent_of(cam), 0, (DWORD)nCam, 0, 1);
    if (!cam2) { logf("dup2: camera copy failed"); return; }
    describe("cam2", cam2);
    g_step = "init camera";
    ((TC0)VF(cam2, 0x1c8))(cam2, 0);
    logf("dup2: cam2 id=%08lx; MainCamera global now %08lx (was %08lx)", id_of(cam2), gget("MainCamera"), id1);
    gset("MainCamera", id1); gset("MainCamera2", id_of(cam2));
    g_step = "dup group";
    newgrp = ((TC5)VF(grp, 0x1b8))(grp, 0, gp, 0, (DWORD)nGrp, 0, 1);
    if (!newgrp) { logf("dup2: group copy failed"); return; }
    describe("newgrp", newgrp); h2 = children(newgrp, 1);
    if (!h2) { logf("dup2: no hero in the new group"); return; }
    inputs("after group copy"); events("h2", h2, 0);
    {   // per-player HUD object (ZGameOSD, index at +0x22db, 0-based) lives on its own group
        static const char nOsd[] = "GameOSDP2";
        DWORD osd1 = R(h1 + 0x852), og = R(osd1 + 0x44), og2, osd2;
        g_step = "dup osd";
        if (!patch_osd_copy() || !patch_osd_tick()) return;
        g_newosd = 0;
        og2 = ((TC5)VF(og, 0x1b8))(og, 0, parent_of(og), 0, (DWORD)nOsd, 0, 0);
        if (!og2) { logf("dup2: osd copy failed"); return; }
        events("osdgrp2", og2, 0); osd2 = g_newosd; inputs("after osd copy");
        *(DWORD *)(ff + OFF_INPUTS) = osd1;                      // never let the copy take player 1's slot
        if (!osd2 || osd2 == osd1) { logf("dup2: no new ZGameOSD"); return; }
        *(DWORD *)(osd2 + 0x22db) = 1; *(DWORD *)(ff + OFF_INPUTS + 4) = osd2;
        g_step = "init osd";
        ((TC0)VF(og2, 0x1c8))(og2, 0);
        *(DWORD *)(ff + OFF_INPUTS) = osd1; *(DWORD *)(ff + OFF_INPUTS + 4) = osd2;
        inputs("after osd init");
    }
    g_step = "fields2";
    *(DWORD *)(h2 + 0x684) = 2;
    if (!R(h2 + 0x54)) { t = (DWORD)((ALLOC)VA_FN_ALLOC)(0x18); ((TC2)VA_FN_TEAMCTOR)(t, 0, h2, 0); *(DWORD *)(h2 + 0x54) = t; *(DWORD *)(t + 8) = 4; }
    *(DWORD *)(h2 + 0x846) = R(h1 + 0x846); *(DWORD *)(h2 + 0x84e) = follow_cam(h1, h2, cam2); *(DWORD *)(h2 + 0x85e) = 0; *(DWORD *)(h2 + 0x60e) = R(h1 + 0x60e);
    g_step = "position2";
    b = R(grp + 8); rdmem(b, m, 36); rdmem(b + 0x24, p, 12); p[0] += g_off[0]; p[1] += g_off[1]; p[2] += g_off[2];
    ((TC2)VF(newgrp, 0x74))(newgrp, 0, (DWORD)m, (DWORD)p);
    draw_osd2(h1, h2, cam2);
    g_step = "init group"; squad_before(ff);
    ((TC0)VF(newgrp, 0x1c8))(newgrp, 0);
    if (!R(h2 + 0x852)) {   // the group init skipped ClassInit2 (flag 0x800000 already set by then)
        g_step = "hero init2"; logf("dup2: calling hero init2 (+0x158)");
        ((TC0)VF(h2, 0x158))(h2, 0);
    }
    squad_after(ff, h2);
    g_step = "give items"; give_items(h1, h2); g_step = "vision"; vis_register(h2); patch_herotick(); patch_rules2(); patch_options();
    g_step = "after dup2";
    logf("dup2: done"); dump(); inputs("end");
}

// ---- split screen: what the MP controller does at 0x005a4750, for two live cameras ----
#define OFF_RENDER 0x190Fu
#define VA_FN_VIEWADDCAM (0x00648E50u + g_delta)
#define VA_FN_VIEWRECT   (0x0064DDE0u + g_delta)
static void show_view(const char *w, DWORD v) {
    if (v) logf("%s: view %08lx vt=%08lx rect=%ld,%ld,%ld,%ld ready=%lu pending=%ld", w, v, R(v) - g_delta, (long)R(v + 0x10061), (long)R(v + 0x10065),
        (long)R(v + 0x10069), (long)R(v + 0x1006d), R(v + 0x10028) & 0xff, (long)R(v + 0x1010d)); else logf("%s: no view", w);
}
// The HUD lays its pieces out again only when its cached camera (+0x368) or field of view (+0x36c) changes (end of
// 0x005a76c0), never when the view's size does: forget the cached camera after every view size change.
static void relayout_huds(void) {
    DWORD ff = R(VA_G_FFGAME), k, o, d;
    for (k = 0; k < 2; k++) { o = R(ff + OFF_INPUTS + 4 * k); d = o ? R(o + 0x1d0f) : 0; if (d && R(d) == VA_VT_ONSCREEN) { int n = sprites_forget(d); *(DWORD *)(d + 0x368) = 0; logf("hud %lu: %d pieces measure the screen again", k + 1, n); } }
}
static void split_screen(void) {
    DWORD ff = R(VA_G_FFGAME), h1 = R(ff + OFF_HERO_TABLE + 4), h2 = R(ff + OFF_HERO_TABLE + 8), r = R(R(VA_G_ENGINE) + OFF_RENDER), c1, c2, v0, v1; long w, h, rc[4];
    if (!h1 || !h2 || !r) { logf("split: need two heroes"); return; }
    c1 = obj_of(R(h1 + 0x676)); c2 = obj_of(R(h2 + 0x676));
    g_step = "split query";
    w = (long)((TC0)VF(r, 0xd8))(r, 0); h = (long)((TC0)VF(r, 0xdc))(r, 0);
    v0 = ((TCX1)VF(r, 0xa4))(r, 0, 0); v1 = ((TCX1)VF(r, 0xa4))(r, 0, 1);
    logf("split: render %08lx vt=%08lx size %ldx%ld cams %08lx %08lx", r, R(r) - g_delta, w, h, c1, c2); show_view("v0", v0); show_view("v1", v1);
    if (!c1 || !c2 || !v0 || v1 || w < 64 || h < 64) { logf("split: unexpected state, nothing done"); return; }
    g_step = "split remove cam2"; ((TCX1)VF(r, 0xb8))(r, 0, c2);
    g_step = "split create view"; v1 = ((TCX1)VF(r, 0xa0))(r, 0, 1);
    if (!v1) { logf("split: no view 1"); return; }
    *(DWORD *)(c1 + 0x48) |= 0x400000; *(DWORD *)(c2 + 0x48) |= 0x400000;   // MP sets it on every player's camera
    g_step = "split add cam2"; ((TCX1)VA_FN_VIEWADDCAM)(v1, 0, c2);
    g_step = "split rects";
    rc[0] = 0; rc[1] = h / 2; rc[2] = w; rc[3] = h; ((TCX1)VA_FN_VIEWRECT)(v1, 0, (DWORD)rc);
    rc[1] = 0; rc[3] = h / 2; ((TCX1)VA_FN_VIEWRECT)(v0, 0, (DWORD)rc);
    relayout_huds();
    show_view("v0 after", v0); show_view("v1 after", v1); g_step = "after split";
}

static void set_rect(const char *a) {   // rect <view> <left> <top> <right> <bottom>; experiment helper
    int i = 0; long rc[4] = {0}; DWORD v, r = R(R(VA_G_ENGINE) + OFF_RENDER);
    if (sscanf_s(a, "%d %ld %ld %ld %ld", &i, &rc[0], &rc[1], &rc[2], &rc[3]) != 5 || i < 0 || i > 3) { logf("rect: bad arguments"); return; }
    v = ((TCX1)VF(r, 0xa4))(r, 0, (DWORD)i); if (!v) { logf("rect: no view %d", i); return; }
    ((TCX1)VA_FN_VIEWRECT)(v, 0, (DWORD)rc); relayout_huds(); show_view("rect", v);
}
// engine+0x9b7 = "no new object refs now" (asserts in 0x004ce870). Same save/unlock/restore the engine
// uses itself, through its own methods: vtable +0x10 locks, +0x14 unlocks.
static void with_refs_unlocked(void (*fn)(void)) {
    DWORD eng = R(VA_G_ENGINE); unsigned char was = 0;
    rdmem(eng + 0x9b7, &was, 1);
    logf("ref lock was %d", was);
    if (was) ((TC0)VF(eng, 0x14))(eng, 0);
    fn();
    if (was) ((TC0)VF(eng, 0x10))(eng, 0);
}
//INPUT
// ---- movement trace: the steps of 0x00482370 (59c wanted, 61c, 600 collision, 5f0 apply), for both heroes ----
typedef DWORD(__fastcall *TCM4)(DWORD, DWORD, DWORD, DWORD, DWORD, DWORD);
typedef DWORD(__fastcall *TCM2)(DWORD, DWORD, DWORD, DWORD);
static TCM4 o_m61c, o_m600; static TCM2 o_m5f0, o_m59c; static int g_mvlog;
static int mv_on(DWORD h) { return g_mvlog > 0 && (h == R(R(VA_G_FFGAME) + OFF_HERO_TABLE + 4) || h == R(R(VA_G_FFGAME) + OFF_HERO_TABLE + 8)); }
static void mv_show(const char *w, DWORD h, DWORD v) {
    if (g_mvlog > 0) { g_mvlog--; logf("mv P%lu %s %.3f %.3f %.3f", R(h + 0x684), w, F(v), F(v + 4), F(v + 8)); }
}
static DWORD __fastcall hM59c(DWORD h, DWORD e, DWORD a, DWORD b) { DWORD r = o_m59c(h, e, a, b); if (mv_on(h)) mv_show("59c pos ", h, b); return r; }
static DWORD __fastcall hM61c(DWORD h, DWORD e, DWORD a, DWORD b, DWORD c, DWORD d) { DWORD r = o_m61c(h, e, a, b, c, d); if (mv_on(h)) mv_show("61c out ", h, d); return r; }
static DWORD __fastcall hM600(DWORD h, DWORD e, DWORD a, DWORD b, DWORD c, DWORD d) { DWORD r = o_m600(h, e, a, b, c, d); if (mv_on(h)) mv_show("600 out ", h, d); return r; }
static DWORD __fastcall hM5f0(DWORD h, DWORD e, DWORD a, DWORD b) {
    DWORD r, g; int on = mv_on(h); if (on) mv_show("5f0 in  ", h, b);
    r = o_m5f0(h, e, a, b); if (on) { g = R(R(h + 8) + 0x50); mv_show("5f0 node", h, g + 0x24); } return r;
}
static void mv_trace(int n) {
    DWORD vt = VA_VT_ZFFHERO;
    if (!o_m5f0) {
        if (R(vt + 0x59c) != 0x00483A20u + g_delta || R(vt + 0x61c) != 0x00484380u + g_delta || R(vt + 0x600) != 0x00481570u + g_delta || R(vt + 0x5f0) != 0x00484FF0u + g_delta) { logf("trace: slots unexpected"); return; }
        swap_ptr((void **)(vt + 0x59c), hM59c, (void **)&o_m59c); swap_ptr((void **)(vt + 0x61c), hM61c, (void **)&o_m61c);
        swap_ptr((void **)(vt + 0x600), hM600, (void **)&o_m600); swap_ptr((void **)(vt + 0x5f0), hM5f0, (void **)&o_m5f0);
    }
    g_mvlog = n;
}
// --- enemies see player 2: each actor registers the targets it may see when it loads (0x005a2600); hero 2 comes later ---
// Allies and recruits have no engine AI (actor+0x92a = 0): "ObjectVisible" goes straight to their level script, and that script
// knows one hero only (actor+0x92e = hero 1 for every actor). Any other hero it sees is an armed stranger, so it attacks him.
// Enemies must still get the message. So: drop it when it is about hero 2 and the actor's enemy mask does not hold his team.
static TCM2 o_actormsg; static int g_seefilter = 1; static DWORD g_dropped;
static void sew_order(DWORD a, DWORD data);
static DWORD __fastcall hActorMsg(DWORD self, DWORD edx, DWORD msg, DWORD arg) { sew_order(self, arg);
    static int shown; DWORD ff, h2, ta, to;
    if (arg && ((WORD)msg == (WORD)R(0x007142E4u + g_delta) || (WORD)msg == (WORD)R(0x007142E8u + g_delta))) saw(self, arg, (WORD)msg == (WORD)R(0x007142E4u + g_delta));
    if ((WORD)msg == (WORD)R(0x007142E4u + g_delta) && (ff = R(VA_G_FFGAME)) && (h2 = R(ff + OFF_HERO_TABLE + 8)) && arg && arg == id_of(h2)
        && (ta = R(self + 0x54)) && (to = R(h2 + 0x54)) && !(R(ta + 0xc) & (1u << (R(to + 4) & 31)))) {
        if (shown < 40) { shown++; logf("sight: actor %08lx team %lu ai %d order %lu sees player 2, %s", self, R(ta + 4), R(self + 0x92a) != 0, R(self + 0x77f), g_seefilter ? "notice dropped" : "PASSED ON (filter off)"); }
        if (g_seefilter) { g_dropped++; return 0; }
    }
    return o_actormsg(self, edx, msg, arg);
}
// Level name from the engine's scene path, e.g. SCENES\\SinglePlayer\\C03A\\FF-C03A_MAIN.gms
static int in_level(const char *code) {
    char b[96] = {0}; DWORD e = R(VA_G_ENGINE), p = e ? R(e + 0x2a3) : 0; int i, n = (int)strlen(code);
    if (!p || !rdmem(p, b, 95)) return 0;
    for (i = 0; b[i]; i++) if (b[i] == '\\' && !_strnicmp(b + i + 1, code, n) && b[i + 1 + n] == '\\') return 1;
    return 0;
}
static int patch_call(DWORD at, DWORD to, void *fn, const char *what) {   // redirect one "call rel32"
    BYTE *p = (BYTE *)(at + g_delta); DWORD o;
    if (p[0] != 0xE8 || *(int *)(p + 1) != (int)(to - (at + 5))) { logf("%s: unexpected bytes at %08lx", what, at); return 0; }
    if (!VirtualProtect(p, 5, PAGE_EXECUTE_READWRITE, &o)) return 0;
    *(int *)(p + 1) = (int)((DWORD)fn - (DWORD)(p + 5)); VirtualProtect(p, 5, o, &o); FlushInstructionCache(GetCurrentProcess(), p, 5); return 1;
}
// Gas station map (C02A, corrected by the owner 2026-12-19; was C03A): the door script counts player 1's recruits, so player 2 may not recruit there.
static int no_recruit(DWORD h) { DWORD ff = R(VA_G_FFGAME); return ff && h && h == R(ff + OFF_HERO_TABLE + 8) && in_level("C02A"); }
static void recruit_gate(DWORD hud, DWORD fn) {
    if (no_recruit(R(hud + 0x1d0b))) { logf("recruit: player 2 may not recruit in this level"); return; }
    ((TC0)(fn + g_delta))(hud, 0);
}
static void __fastcall hRecruitOne(DWORD hud, DWORD edx) { recruit_gate(hud, 0x00597D30u); }
static void __fastcall hRecruitAll(DWORD hud, DWORD edx) { recruit_gate(hud, 0x00597C40u); }
static void __fastcall hShowAction(DWORD h, DWORD edx) {   // the "recruit" prompt of player 2
    static const char tP1[] = "ONLY PLAYER 1 RECRUITS HERE";
    if (R(h + 0x9d7) == 6 && no_recruit(h)) { *(DWORD *)(h + 0x9d7) = 0x11; *(DWORD *)(h + 0x9df) = (DWORD)tP1; }
    ((TC0)(0x00591190u + g_delta))(h, edx);
}
// A moving truck carries a ZKillBox. In its "hero" mode (+0x87) it tests the one hero it stores at +0x83: test hero 2 as well.
static DWORD g_kbox; static int g_kbput; static float g_kbmiss; static DWORD g_kbn;
static void put_hero(int p, float *pos);
static void diag_killbox(DWORD k);
static void __fastcall hKillBox(DWORD k, DWORD edx) {
    TC0 f = (TC0)(0x005B1CE0u + g_delta); DWORD ff = R(VA_G_FFGAME), h1, h2; float before;
    diag_killbox(k); g_kbox = k; { static DWORD seen; DWORD g; float m[9], q[3] = {0}; g_kbn++; if ((g = obj_of(R(k + 0x4e))) != 0) { if (seen != k) { seen = k; getpos(g, m, q); logf("killbox %08lx starts at %.0f %.0f %.0f, hero mode %lu", k, q[0], q[1], q[2], R(k + 0x87) & 0xff); } if (g_kbput) { getpos(g, m, q); q[1] += 95; put_hero(g_kbput, q); } } }
    f(k, edx); if (!ff || !(R(k + 0x87) & 0xff)) return;
    h1 = R(ff + OFF_HERO_TABLE + 4); h2 = R(ff + OFF_HERO_TABLE + 8);
    if (!h2 || R(k + 0x83) != h1 || R(h2) != VA_VT_ZFFHERO || ((R(h2 + 0x417) >> 18) & 1)) return;
    before = RF(h2 + 0x7ff); *(DWORD *)(k + 0x83) = h2; f(k, edx); *(DWORD *)(k + 0x83) = h1;
    if (RF(h2 + 0x7ff) != before) { g_kbput = 0; logf("killbox: hit player 2, health %.0f -> %.0f", before, RF(h2 + 0x7ff)); }
}
// Counts bullets of player 1's own side that hit player 2 (they do no damage, but they show an ally is shooting at him).
static TCX1 o_projhit; static DWORD g_allyhits;
static int g_projlog(DWORD h, DWORD info); static DWORD friendly_hit(TCX1 orig, DWORD h, DWORD info, DWORD src);
static DWORD __fastcall hProjHit(DWORD h, DWORD edx, DWORD info) {
    DWORD ff = R(VA_G_FFGAME), src, t; static int shown; g_projlog(h, info);
    if (ff && h == R(ff + OFF_HERO_TABLE + 8) && info && (src = obj_of(R(info + 12))) && src != h && src != R(ff + OFF_HERO_TABLE + 4) && (((TCX1)VF(src, 0x1e0))(src, 0, 0x2007f9) & 0xff) && (t = R(src + 0x54)) && R(t + 4) != 1) {
        g_allyhits++; if (shown < 60) { shown++; logf("ALLY BULLET: actor %08lx team %lu order %lu hit player 2", src, R(t + 4), R(src + 0x77f)); }
    }
    return friendly_hit(o_projhit, h, info, info ? R(info + 12) : 0);
}
static TC0 o_bestact; static int g_noname;
static DWORD __fastcall hBestAct(DWORD h, DWORD edx) {          // the thing in front of him that he can use
    static DWORD told; DWORD a = o_bestact(h, edx); if (g_noname == 3 && deaf()) return a; if (g_noname >= 4 && deaf() && h == hero_of(2)) { static DWORD fake[64]; a = (DWORD)fake; if (g_noname == 5) return a; } else if (a && g_noname && deaf()) { *(DWORD *)(a + 0x7a) = 0; if (g_noname == 2) { logf("test: nameless action, guard off"); return a; } } if (!a || R(a + 0x7a)) return a;
    if (told != a) { told = a; logf("action: %08lx of object %08lx has no name, not offered to player %d", a, R(a + 0x44), h == hero_of(1) ? 1 : 2); } return 0;
}
static void patch_coop_rules(void) {
    static int done; void **slot = (void **)(0x006AE0D8u + g_delta); int n = 0; if (done) return; done = 1;
    if (R((DWORD)slot) == 0x0059E080u + g_delta) { swap_ptr(slot, hActorMsg, (void **)&o_actormsg); n++; } else logf("sight: unexpected slot");
    n += patch_call(0x0059A7F2u, 0x00597D30u, hRecruitOne, "recruit"); n += patch_call(0x0059A7E9u, 0x00597C40u, hRecruitAll, "recruit all");
    n += patch_call(0x0058DA57u, 0x00591190u, hShowAction, "prompt");
    n += patch_call(0x005B1B41u, 0x005B1CE0u, hKillBox, "killbox 1"); n += patch_call(0x005B1C9Cu, 0x005B1CE0u, hKillBox, "killbox 2");
    if (R(VA_VT_ZFFHERO + 0x650) == 0x00591F60u + g_delta) { swap_ptr((void **)(VA_VT_ZFFHERO + 0x650), hBestAct, (void **)&o_bestact); n++; logf("action: nameless ones are not offered"); } else logf("action: unexpected slot");
    if (R(VA_VT_ZFFHERO + 0x668) == 0x005936B0u + g_delta) { swap_ptr((void **)(VA_VT_ZFFHERO + 0x668), hProjHit, (void **)&o_projhit); n++; }
    logf("co-op rules: %d of 8 patches on", n);
}
static void vis_register(DWORD h2) {
    static const char nList[] = "TargetListEnemy", nMsg[] = "Msg_SeerObjectAdd", nFile[] = "coop"; static DWORD ids[512];
    DWORD db = DB(), root = R(db + 0xadc), list = ((TC2)VF(root, 0x25c))(root, 0, (DWORD)nList, 0), l, it[4] = {0}, id, o, t, t2 = R(h2 + 0x54), msg, geo, data[2], hid = id_of(h2); int n = 0, i, foes = 0, friends = 0, in = 0;
    patch_coop_rules(); l = list ? R(list + 0x18) : 0; if (!l || !t2) { logf("vision: no target list"); return; }
    ((TCX1)VF(l, 0x4c))(l, 0, (DWORD)it); id = ((TCX1)VF(l, 0x5c))(l, 0, (DWORD)it);
    while (it[0] && n < 512) { ids[n++] = id; id = ((TCX1)VF(l, 0x5c))(l, 0, (DWORD)it); }
    msg = ((TC4)VF(db, 0x114))(db, 0, (DWORD)nMsg, 0, (DWORD)nFile, 2) & 0xffff;
    for (i = 0; i < n; i++) {
        o = obj_of(ids[i]); if (o == h2) { in = 1; continue; }
        if (!o || !(t = R(o + 0x54)) || !(((TCX1)VF(o, 0x1e0))(o, 0, 0x2007f9) & 0xff)) continue;
        if (R(t + 0xc) & (1u << (R(t2 + 4) & 31))) foes++; else { friends++; continue; }
        geo = obj_of(((TC0)VF(o, 0x678))(o, 0)); if (!geo) continue;
        data[0] = ids[i]; data[1] = hid; ((TC3)VF(o, 0x130))(o, 0, geo, msg, (DWORD)data);
    }
    logf("vision: %d targets in the list, player 2 %s; told %d enemies to watch player 2, not the %d others", n, in ? "is in it" : "MISSING", foes, friends);
}
//RULES
//DIAG
// --- one charisma for both: what either player gains or spends changes both ---
#define VA_FN_CHARBAR (0x005A5E90u + g_delta)
static void share_charisma(DWORD h1, DWORD h2) {
    static int last; DWORD o[2], d; int t[2], k, v, max;
    o[0] = R(h1 + 0x852); o[1] = R(h2 + 0x852); if (!o[0] || !o[1]) return;
    max = (int)R(o[0] + 0x1fbe); for (k = 0; k < 2; k++) t[k] = (int)R(o[k] + 0x1fba) * 100 + (int)R(o[k] + 0x1fb6);
    if (g_chpair != h2) { g_chpair = h2; last = t[0]; t[1] = -1; v = last; } else { v = last + (t[0] - last) + (t[1] - last); }
    if (v < 0) v = 0; if (v > max * 100 + 99) v = max * 100 + 99;
    if (t[0] == v && t[1] == v) return;
    for (k = 0; k < 2; k++) { *(int *)(o[k] + 0x1fbe) = max; *(int *)(o[k] + 0x1fba) = v / 100; *(int *)(o[k] + 0x1fb6) = v % 100; d = R(o[k] + 0x1d0f); if (d) ((TCX1)VA_FN_CHARBAR)(d, 0, (DWORD)(v % 100)); }
    logf("charisma: shared now %d.%02d (was %d.%02d)", v / 100, v % 100, last / 100, last % 100); last = v;
}
// --- a fallen player stays down until the other one walks to the body and uses a medkit; both down = the game's own death menu ---
#define VA_FN_HEROTICK (0x0058D000u + g_delta)
static TC0 o_herotick; static int g_offer[3]; static DWORD g_revives;
static DWORD find_medkit(DWORD h) {   // prefers one that is not in the hand
    DWORD ids[40], hand = ((TC0)VF(h, 0x504))(h, 0), best = 0; int i, n = item_ids(h, ids, 40);
    for (i = 0; i < n; i++) { DWORD o = obj_of(ids[i]); const char *s = o ? item_name(o) : NULL; if (s && !strncmp(s, "FirstAid", 8)) { best = ids[i]; if (o != hand) break; } }
    return best;
}
static void revive(DWORD h, DWORD mate, DWORD kit) {
    static const char nMsg[] = "MSG_REMOVEITEMFROMINVENTORY", nFile[] = "coop"; DWORD db = DB(), msg; int before = name_count(h, "FirstAid_Large");
    g_step = "revive"; msg = ((TC4)VF(db, 0x114))(db, 0, (DWORD)nMsg, 0, (DWORD)nFile, 3) & 0xffff;
    ((TC3)VF(h, 0x130))(h, 0, h, msg, kit); ((TC0)VF(mate, 0x658))(mate, 0); *(DWORD *)(mate + 0x817) = 0; g_revives++; g_restoreat[R(mate + 0x684) == 2 ? 2 : 1] = (GetTickCount() + 500) | 1;
    logf("revive: player %lu revived player %lu, medkits %d -> %d, health %.0f, dead now %d", R(h + 0x684), R(mate + 0x684), before, name_count(h, "FirstAid_Large"), RF(mate + 0x7ff), is_dead(mate)); leave_water(mate, h); g_step = "idle";
}
// What a revived player lost while down (the weapon in his hand at least) comes back from the last snapshot before he fell.
static INVSET *inv_of(int p) { return p == 2 ? &g_inv2 : &g_inv1; }
static int g_rp; static void do_restore(void) { DWORD h = hero_of(g_rp); const char *s; restore_items(h, inv_of(g_rp)); s = item_name(((TC0)VF(h, 0x504))(h, 0)); logf("revived player %d: things back, %d kept, hand '%s'", g_rp, inv_of(g_rp)->n, s ? s : "-"); }
static void do_hand(void) { put_in_hand(hero_of(g_rp), &g_handv[g_rp]); }
static void inv_restore_tick(void) {
    { int q; for (q = 1; q <= 2; q++) if (g_handat[q]) { DWORD hh = hero_of(q);
        if (!hh || is_dead(hh) || GetTickCount() - g_handat[q] > 6000) { logf("hand: player %d keeps what he holds", q); g_handat[q] = 0; }
        else if (!hero_busy(hh)) { g_rp = q; g_step = "hand"; with_refs_unlocked(do_hand); g_step = "idle"; } } }
    int p; DWORD h; for (p = 1; p <= 2; p++) {
        if (!g_restoreat[p] || (int)(GetTickCount() - g_restoreat[p]) < 0) continue;
        h = hero_of(p); if (h && !is_dead(h) && inv_of(p)->n) { g_rp = p; g_step = "restore items"; with_refs_unlocked(do_restore); g_step = "idle"; } g_restoreat[p] = 0;
    }
}
static void down_tick(int p, DWORD h, DWORD m, float dt) {   // player p is down, the other one (m) is up
    static char tdead[3][64]; float mt[9], a[3] = {0};
    *(DWORD *)(h + 0x817) = 0;
    if (!g_out[p]) {
        g_left[p] -= dt; getpos(h, mt, a); fallen_icon(h, a); fallen_icon(m, a);
        if (g_left[p] <= 0.0f) { g_out[p] = 1; g_spec[p] = -1; g_fly[p].on = 0; g_outsince[p] = GetTickCount(); logf("player %d was not revived in time: spectator until the next level or restart", p); }
        else sprintf_s(tdead[p], sizeof tdead[p], L("YOU ARE DOWN: %d", "EST\303\201S CA\303\215DO: %d"), secs(g_left[p]));
    } else {
        if (spec_next(p)) { DWORD ids[12]; int n = spec_allies(m, ids, 12); g_spec[p] = g_spec[p] >= n ? -1 : g_spec[p] + 1; g_fly[p].on = 0; logf("spectator %d: view %d of %d allies", p, g_spec[p], n); }
        if (g_spec[p] < 0) sprintf_s(tdead[p], sizeof tdead[p], L("FREE CAMERA   %s: NEXT", "C\303\201MARA LIBRE   %s: SIGUIENTE"), p == 1 ? L("SPACE", "ESPACIO") : "R1"); else if (g_spec[p]) sprintf_s(tdead[p], sizeof tdead[p], L("WATCHING ALLY %d   %s: NEXT", "VIENDO ALIADO %d   %s: SIGUIENTE"), g_spec[p], p == 1 ? "SPACE" : "R1"); else sprintf_s(tdead[p], sizeof tdead[p], L("WATCHING PARTNER   %s: NEXT", "VIENDO COMPA\303\221ERO   %s: SIGUIENTE"), p == 1 ? "SPACE" : "R1");
    }
    *(DWORD *)(h + 0x9d7) = 0x11; *(DWORD *)(h + 0x9df) = (DWORD)live_text(p, tdead[p]);
}
static DWORD __fastcall hHeroTick(DWORD h, DWORD edx) {
    static char tRev[3][64]; static DWORD lastsnap[3], lasttick[3];
    DWORD ff = R(VA_G_FFGAME), h1 = R(ff + OFF_HERO_TABLE + 4), h2 = R(ff + OFF_HERO_TABLE + 8), m, kit, n = GetTickCount(), r; float a[3] = {0}, b[3] = {0}, mt[9], d, dt; int p, q;
    if (!h1 || !h2 || (h != h1 && h != h2) || R(h1) != VA_VT_ZFFHERO || R(h2) != VA_VT_ZFFHERO || !R(h2 + 0x852)) return o_herotick(h, edx);
    m = h == h1 ? h2 : h1; p = h == h1 ? 1 : 2; q = 3 - p;
    dt = (float)(n - lasttick[p]) / 1000.0f; if (dt > 0.1f) dt = 0.1f; lasttick[p] = n;      // real time, but a paused or loading game does not count
    if (is_dead(h) != g_wasdead[p]) { g_wasdead[p] = is_dead(h); g_left[p] = g_limit; if (!g_wasdead[p]) g_out[p] = 0; logf("player %d %s", p, g_wasdead[p] ? "is down" : "is up"); }
    if (h == h1) { share_charisma(h1, h2); recruits_tick(); }
    else if (!is_dead(h)) {                                        // player 2 has no wheel: do not leave him with an empty grenade or molotov
        static DWORD since; DWORD w = ((TC0)VF(h, 0x504))(h, 0); const char *s = w ? item_name(w) : NULL;
        if (!s || !throw_empty(h, w, s)) since = 0; else if (!since) since = n | 1; else if (n - since > 1500) { since = 0; logf("player 2: '%s' is empty", s); next_item(h); }
    }
    if (!is_dead(h) && !g_restoreat[p]) unstick_tick(p, h);
    if (!is_dead(h) && !g_restoreat[p] && n - lastsnap[p] > 300) { lastsnap[p] = n; inv_snap(h, inv_of(p)); if (p == 2) keep_now(0); }
    if (is_dead(h)) { g_offer[p] = 0; if (!is_dead(m)) { down_tick(p, h, m, dt); r = o_herotick(h, edx); if (R(h + 0x9d7) == 0x11) ((TC0)(0x00591190u + g_delta))(h, 0); return r; } }
    else if (is_dead(m) && g_out[q]) { g_offer[p] = 0; if (n - g_outsince[q] < 5000) say(h, L("PARTNER LOST UNTIL THE NEXT LEVEL", "COMPA\303\221ERO PERDIDO HASTA EL SIGUIENTE NIVEL")); }
    else if (is_dead(m)) {
        getpos(h, mt, a); getpos(m, mt, b); a[0] -= b[0]; a[1] -= b[1]; a[2] -= b[2]; d = a[0] * a[0] + a[1] * a[1] + a[2] * a[2];
        kit = find_medkit(h); sprintf_s(tRev[p], sizeof tRev[p], "%s: %d", d >= 200.0f * 200.0f ? L("PARTNER DOWN", "COMPA\303\221ERO CA\303\215DO") : kit ? L("REVIVE PARTNER", "REANIMAR COMPA\303\221ERO") : L("YOU NEED A MEDKIT", "NECESITAS UN BOTIQU\303\215N"), secs(g_left[q]));
        if (d >= 200.0f * 200.0f) { g_offer[p] = 0; say(h, live_text(3 + p - 1, tRev[p])); }
        else if (kit && g_offer[p] && R(h + 0x9d3) == 0x11 && (R(h + 0x66c) & 0xff)) { *(BYTE *)(h + 0x66c) = 0; *(BYTE *)(h + 0x66b) = 0; g_offer[p] = 0; revive(h, m, kit); }
        else { *(DWORD *)(h + 0x9d7) = 0x11; *(float *)(h + 0x9db) = 1.0f; *(DWORD *)(h + 0x9df) = (DWORD)live_text(3 + p - 1, tRev[p]); g_offer[p] = kit != 0; }
    } else g_offer[p] = 0;
    return o_herotick(h, edx);
}
// 0x00595250 starts a fallen hero's ragdoll. Single player keeps ONE slot for the hero and halts (int3) when it is taken, which
// happens with both players down; the multiplayer branch falls back to a common slot, then to a falling animation. Use that branch always.
static void patch_ragdoll(void) {
    BYTE *p = (BYTE *)(0x0059537Au + g_delta); DWORD o; static int done; if (done) return; done = 1;
    if (p[0] != 0x74 || p[1] != 0x68) { logf("ragdoll: unexpected bytes"); return; }
    if (!VirtualProtect(p, 2, PAGE_EXECUTE_READWRITE, &o)) return;
    p[0] = p[1] = 0x90; VirtualProtect(p, 2, o, &o); FlushInstructionCache(GetCurrentProcess(), p, 2); logf("ragdoll fallback on");
}
static void patch_herotick(void) {
    patch_ragdoll();
    void **slot = (void **)(VA_VT_ZFFHERO + 0x160);
    if (!o_herotick && R((DWORD)slot) == VA_FN_HEROTICK) { swap_ptr(slot, hHeroTick, (void **)&o_herotick); logf("hero tick hooked"); }
}
// --- test helpers ---
static void kill_hero(int p) { DWORD h = R(R(VA_G_FFGAME) + OFF_HERO_TABLE + 4 * p); static const char nMsg[] = "MSG_InstantDeath", nFile[] = "coop"; DWORD db = DB(), msg; if (!h) return;
    msg = ((TC4)VF(db, 0x114))(db, 0, (DWORD)nMsg, 0, (DWORD)nFile, 4) & 0xffff; logf("test: killing player %d", p); ((TC3)VF(h, 0x128))(h, 0, msg, 0, 0); }
static void put_hero(int p, float *pos) {   // same heading, new place
    DWORD h = R(R(VA_G_FFGAME) + OFF_HERO_TABLE + 4 * p); float m[9], o[3] = {0}, q[3] = {0}; if (!h) return; getpos(h, m, o);
    ((TC2)VF(h, 0x5f0))(h, 0, (DWORD)m, (DWORD)pos); getpos(h, m, q); logf("test: player %d moved %.0f %.0f %.0f -> wanted %.0f %.0f %.0f, now %.0f %.0f %.0f", p, o[0], o[1], o[2], pos[0], pos[1], pos[2], q[0], q[1], q[2]);
}
static void look_name(DWORD o, char *out, size_t n);
static void list_allies(const char *arg) {  // "al": everyone who is not an enemy; "al <p> <n>": put player p beside number n
    DWORD ff = R(VA_G_FFGAME), i, n = R(ff + 0x4b0), a, t, h1 = R(ff + OFF_HERO_TABLE + 4); float m[9], q[3], c[3]; int p = 0, want = -1, k = 0;
    if (!ff || !hero_of(1) || !R(h1 + 0x852)) { logf("al: no game running"); return; } sscanf(arg, "%d %d", &p, &want); getpos(h1, m, c);
    for (i = 0; i < n && i < 400; i++) {
        a = R(R(ff + 0x4b4 + 4 * i) + 4); if (!a || !(t = R(a + 0x54)) || R(t + 4) == 1) continue;
        q[0] = q[1] = q[2] = 0; getpos(a, m, q);
        if (want < 0 && k < 40) { char nm[48]; look_name(a, nm, sizeof nm); logf("ally %d is id %08lx %s", k, id_of(a), nm); } if (want < 0 && k < 40) logf("ally %d: %08lx team %lu ai %d order %lu leader %s dist %.0f at %.0f %.0f %.0f", k, a, R(t + 4), R(a + 0x92a) != 0, R(a + 0x77f), R(a + 0x92e) == h1 ? "P1" : R(a + 0x92e) ? "P2" : "-", sqrt((q[0]-c[0])*(q[0]-c[0]) + (q[1]-c[1])*(q[1]-c[1]) + (q[2]-c[2])*(q[2]-c[2])), q[0], q[1], q[2]);
        if (k == want) { q[0] += 90; q[1] += 100; put_hero(p, q); } k++;
    }
    logf("allies %d, recruits P1 %lu P2 %lu, dropped notices %lu, ally bullets %lu, filter %d, C02A %d, scene %s", k, R(R(h1 + 0x852) + 0x1fae), R(ff + OFF_HERO_TABLE + 8) ? R(R(R(ff + OFF_HERO_TABLE + 8) + 0x852) + 0x1fae) : 0, g_dropped, g_allyhits, g_seefilter, in_level("C02A"), (char *)R(R(VA_G_ENGINE) + 0x2a3));
}
static void test_recruit(const char *arg) {   // join <p> [1]: recruit; 1 = ignore the level's list of people who may not be recruited yet
    int p = 0, force = 0, k; DWORD h, o, n, sn[2]; sscanf_s(arg, "%d %d", &p, &force); if (p < 1 || p > 2 || !(h = hero_of(p)) || !(o = R(h + 0x852))) return;
    for (k = 1; k <= 2; k++) if (hero_of(k)) { DWORD q = R(hero_of(k) + 0x852); sn[k - 1] = R(q + 0x4ef); logf("test: player %d: not recruitable %lu, finder %08lx, room %lu of %lu", k, sn[k - 1], R(q + 0x4f7), R(q + 0x1fae), R(q + 0x1fba)); }
    logf("test: player %d recruits%s", p, force ? " (forced)" : ""); n = R(o + 0x4ef); if (force) *(DWORD *)(o + 0x4ef) = 0;
    ((TCX1)(0x0059A7E0u + g_delta))(o, 0, 0); if (force && !R(o + 0x4ef)) *(DWORD *)(o + 0x4ef) = n;
}
static void test_kbox(int p) { float m[9], q[3] = {0}, w[3] = {0}; DWORD g = g_kbox ? obj_of(R(g_kbox + 0x4e)) : 0; if (!g) { logf("test: no kill box running"); return; } getpos(g, m, q); logf("kill box %08lx hero mode %lu on %lu", g_kbox, R(g_kbox + 0x87) & 0xff, R(g_kbox + 0x82) & 0xff); if (hero_of(1)) getpos(hero_of(1), m, w); logf("kill box at %.0f %.0f %.0f, player 1 at %.0f %.0f %.0f, health P1 %.0f P2 %.0f", q[0], q[1], q[2], w[0], w[1], w[2], hero_of(1) ? RF(hero_of(1) + 0x7ff) : 0.0f, hero_of(2) ? RF(hero_of(2) + 0x7ff) : 0.0f); if (p) { q[1] += 95; put_hero(p, q); } }
static void win_info(const char *name) {   // win <global name>: object, parents and children with their local positions
    char nm[40] = {0}; DWORD o, c; int i, k; float m[12]; sscanf_s(name, "%39s", nm, (unsigned)sizeof nm); o = obj_of(gget(nm)); logf("win '%s' = %08lx", nm, o);
    for (i = 0, c = o; c && i < 8; i++, c = parent_of(c)) { describe("  up", c); rdmem(R(c + 8), m, 48); for (k = 0; k < 4; k++) logf("      %.3f %.3f %.3f", m[3 * k], m[3 * k + 1], m[3 * k + 2]); }
}
// --- the map (and other full-screen menu pages) fitted inside player 1's half: the menu windows have a camera of their own ---
static int g_fit = 1;                                              // 1 = camera rectangle (winpos), 2 = wider field of view, 0 = off
static int shown(DWORD o) { return o && !(R(R(o + 8) + 0x3c) & 0xc00); }
static int g_dirty;
static int is_class(DWORD o, DWORD id) { DWORD c; int i; for (c = R(o + 0xc), i = 0; c && i < 20; c = R(c + 0xc), i++) if (R(c + 0x23) == id) return 1; return 0; }   // as 0x004db9a0
static int is_group(DWORD o) { return (R(R(o + 0xc) + 0x23) & 0x100000) != 0; }
static void redo_layout(DWORD o, int depth) {      // windows keep their laid-out shape until +0x90 is set (0x004f1140 does that when a window moves)
    DWORD b; int i; if (depth > 8 || !is_group(o)) return;
    for (b = R(o + 0x50), i = 0; b && i < 400; b = R(b + 0x60), i++) {
        DWORD q = R(b + 0x54); if (!q) continue;
        if (is_class(q, 0x20002c)) { *(BYTE *)(q + 0x90) = 1; g_dirty++; }
        redo_layout(q, depth + 1);
    }
}
// 0x004eed30 (vt+0x220 of the 7 window classes) sizes a window in screen pixels and so undoes a smaller camera rectangle.
// While the map is fitted, let it compute as if the view were still the whole screen: the small view then shrinks all of it alike.
// A camera draws into (its view's rectangle) x (its own rectangle), 0x0065c530. The map has five cameras, one per layer, so the
// one thing to change is player 1's view: while the map is open it is a small screen of the normal shape at the top centre.
static DWORD g_fitview, g_fitview2; static int g_fitviewon(void) { return g_fitview != 0; } static int g_fitlog; static long g_scrw, g_scrh;
static int __fastcall fake_w(DWORD self, DWORD edx) { return (int)g_scrw; }
static int __fastcall fake_h(DWORD self, DWORD edx) { return (int)g_scrh; }
static DWORD g_fakevt[2], g_fakedisp[1];
typedef void(__fastcall *SETVP)(DWORD, DWORD, float, float, float, float);
typedef void(__fastcall *BEGINCAM)(DWORD, DWORD, DWORD);
static void __fastcall hBeginCam(DWORD view, DWORD edx, DWORD a) {       // 0x0065c050: wipe the screen once a frame while the map is small (in the rebel base nobody draws player 2's half: it kept the full-size map)
    static DWORD last; DWORD f = R(R(VA_G_ENGINE) + 0x3c), r;
    if (g_fitview && (view == g_fitview || view == g_fitview2) && f != last) {
        last = f; r = R(view + 0x10051);
        ((SETVP)VF(r, 0x134))(r, 0, 0.0f, 0.0f, (float)g_scrw, (float)g_scrh); ((TC2)VF(r, 0x138))(r, 0, 3, 0);
    }
    ((BEGINCAM)(0x0065C050u + g_delta))(view, edx, a);
}
static int g_menup = 1;                    // whose half the open menu is in: the player who opened it (owner, 2026-12-19). g_p2open: player 2's last button or step that opens one
static int menu_cam(void) {               // player 2's menu covers the lower half; the upper one is then drawn by view 1, so it looks through player 1's camera
    DWORD h1 = hero_of(1), h2 = hero_of(2), c1, c2, b; float m[9], c[3]; if (!g_fitview || g_menup != 2 || !h1 || !h2) return 0;
    c1 = R(h1 + 0x84e); c2 = R(h2 + 0x84e); if (!c1 || !c2 || c1 == c2) return 0;      // the follow cameras, as spec_camera does; the game sets player 2's again every tick, so this also runs right after that
    b = R(c1 + 8); if (rdmem(b, m, 36) && rdmem(b + 0x24, c, 12)) ((TC2)VF(c2, 0x74))(c2, 0, (DWORD)m, (DWORD)c);
    return 1;
}
static void set_fitview(int on) {
    DWORD r = R(R(VA_G_ENGINE) + OFF_RENDER), v0, v1, o; long rc[4]; int i; static int hooked;
    v0 = ((TCX1)VF(r, 0xa4))(r, 0, 0); v1 = ((TCX1)VF(r, 0xa4))(r, 0, 1); g_fitview = 0; if (!v0 || !v1) return;
    g_scrw = (long)((TC0)VF(r, 0xd8))(r, 0); g_scrh = (long)((TC0)VF(r, 0xdc))(r, 0);
    g_fakevt[0] = (DWORD)fake_w; g_fakevt[1] = (DWORD)fake_h; g_fakedisp[0] = (DWORD)g_fakevt;
    for (i = 0; !hooked && i < 64; i++) {
        DWORD *q = (DWORD *)(R(v0) + 4 * i); if (R((DWORD)q) != 0x0065C050u + g_delta) continue;
        if (VirtualProtect(q, 4, PAGE_READWRITE, &o)) { *q = (DWORD)hBeginCam; VirtualProtect(q, 4, o, &o); hooked = 1; logf("view hook at slot +%x", 4 * i); }
    }
    { static int low; int p2 = on && g_menup == 2; long top = p2 ? g_scrh / 2 : 0;
      if (p2 || low) { rc[0] = 0; rc[1] = p2 ? 0 : g_scrh / 2; rc[2] = g_scrw; rc[3] = rc[1] + g_scrh / 2; ((TCX1)VA_FN_VIEWRECT)(v1, 0, (DWORD)rc); } low = p2;
      rc[0] = on ? g_scrw / 4 : 0; rc[1] = top; rc[2] = on ? g_scrw * 3 / 4 : g_scrw; rc[3] = top + g_scrh / 2; ((TCX1)VA_FN_VIEWRECT)(v0, 0, (DWORD)rc); }
    if (on) { g_fitview2 = v1; g_fitview = v0; }
    { DWORD h1 = hero_of(1), od = h1 ? R(h1 + 0x852) : 0, d = od ? R(od + 0x1d0f) : 0; if (d && R(d) == VA_VT_ONSCREEN && R(d + 0x69d) && R(d + 0x69d) < 25) { *(BYTE *)(d + 0x899) = 1; logf("map icons: %lu placed again", R(d + 0x69d)); } }   // they were placed before the map was fitted
    relayout_huds(); show_view(on ? "map view" : "normal view", v0);
}
typedef void(__fastcall *LAYOUT)(DWORD, DWORD, DWORD, DWORD, DWORD, float *, float *, float *, DWORD);   // 7 stack arguments (ret 0x1c)
static void __fastcall hLayout(DWORD self, DWORD edx, DWORD disp, DWORD cam, DWORD m, float *in, float *pos, float *scale, DWORD m2) {
    int fit = g_fitview && R(disp + 0xc) == g_fitview;        // 0x0065f5d0: a display's size is the size of the view at +0xc
    ((LAYOUT)(0x004EED30u + g_delta))(self, edx, fit ? (DWORD)g_fakedisp : disp, cam, m, in, pos, scale, m2);
    if (g_fitlog > 0) { g_fitlog--; logf("layout %08lx fit %d size %.0f x %.0f in %.1f %.1f %.1f pos %.1f %.1f %.1f scale %.3f %.3f", self, fit, RF(self + 0x22), RF(self + 0x26), in[0], in[1], in[2], pos[0], pos[1], pos[2], scale[0], scale[1]); }
}
// The map icons are pieces of player 1's HUD, placed for a 1280x720 screen (0x005aa710); the fitted map is half as big.
typedef void(__fastcall *PLACE)(DWORD, DWORD, DWORD, DWORD, int, int, DWORD);
#define ICON_SCALE 0.625f                                          // 20 pixels instead of 32 on a map half as big
static void icon_scale(DWORD w, float s) {                         // the widget's pieces (+0x62..+0x66), scale at +8/+0xc; only ones nobody else has scaled
    DWORD a = R(w + 0x62), e = R(w + 0x66), q; for (; a && a < e && e - a <= 256; a += 4) if ((q = R(a)) != 0 && (RF(q + 8) == 1.0f || RF(q + 8) == ICON_SCALE)) { *(float *)(q + 8) = s; *(float *)(q + 0xc) = s; }
    *(BYTE *)(w + 0xa6) = 1;
}
static void __fastcall hPlaceIcon(DWORD w, DWORD edx, DWORD ax, DWORD ay, int x, int y, DWORD which) {
    if (g_fitview) { x = (x + 16) / 2 - 10; y = (y + 16) / 2 - 10; }          // x, y = centre - 16; small ones: centre - 10
    icon_scale(w, g_fitview ? ICON_SCALE : 1.0f);
    ((PLACE)(0x005ED1E0u + g_delta))(w, edx, ax, ay, x, y, which);
}
static void patch_layout(void) {
    static const DWORD at[7] = {0x006980BC, 0x00698338, 0x006995FC, 0x00699884, 0x0069A198, 0x0069A8B4, 0x0069C03C}; static int done; int i, n = 0; DWORD o, *q;
    if (done) return; done = 1; logf("map icons: patch %d", patch_call(0x005AA9B5u, 0x005ED1E0u, hPlaceIcon, "map icons"));
    for (i = 0; i < 7; i++) {
        q = (DWORD *)(at[i] + g_delta); if (*q != 0x004EED30u + g_delta || !VirtualProtect(q, 4, PAGE_READWRITE, &o)) continue;
        *q = (DWORD)hLayout; VirtualProtect(q, 4, o, &o); n++;
    }
    logf("layout hook on %d of 7 window classes", n);
}
static void menu_fit(void) {
    static DWORD cam, lastsig; static int on; int ovl = 0, mouse = 0; float wp[4], fov; DWORD ff = R(VA_G_FFGAME), h1 = ff ? R(ff + OFF_HERO_TABLE + 4) : 0, h2 = ff ? R(ff + OFF_HERO_TABLE + 8) : 0, w, c, b, g, sig = 0; int open, i, k; char nm[32], line[400]; int n = 0;
    if (!h1 || !h2 || R(h1) != VA_VT_ZFFHERO || R(h2) != VA_VT_ZFFHERO || !R(h2 + 0x852)) { g_fitview = 0; cam = 0; on = 0; return; }
    w = obj_of(gget("ZWINDOWSP1")); c = w ? R(w + 0x6f) : 0; if (!c) return;
    line[0] = 0;
    for (b = R(w + 0x50), i = 0; b && i < 40; b = R(b + 0x60), i++) {     // log which menu pages are visible, when that changes
        DWORD o = R(b + 0x54); if (!shown(o) || !is_group(o)) continue;
        for (g = R(o + 0x50), k = 0; g && k < 60; g = R(g + 0x60), k++) { DWORD q = R(g + 0x54); if (!shown(q)) continue; sig = sig * 31 + q; nm[0] = 0; if (R(q + 4)) rdmem(R(q + 4), nm, 31); nm[31] = 0; if (!strcmp(nm, "Overlay") || !strcmp(nm, "Objectives")) ovl = 1; if (!strcmp(nm, "Mouse")) mouse = 1; if (n < 350) n += sprintf_s(line + n, sizeof line - n, " %s", nm); }
    }
    if (sig != lastsig) { lastsig = sig; logf("menu pages visible:%s", line); }
    if (c != cam) { cam = c; on = 0; rdmem(c + 0x171, wp, 16); fov = RF(c + 0x5c); logf("menu camera %08lx winpos %.2f %.2f %.2f %.2f fov %.3f", c, wp[0], wp[1], wp[2], wp[3], fov); }
    patch_layout(); open = g_fit && (shown(obj_of(gget("ZoneMap"))) || shown(obj_of(gget("SubZoneMap"))) || (ovl && mouse));   // the pause and game over pages show "Overlay" and "Mouse"
    if (open == on) return;
    on = open; if (open) { DWORD t = GetTickCount(); g_menup = t - g_popen[2] < 1500 ? 2 : t - g_popen[1] < 1500 ? 1 : !on_pad(2) ? 2 : 1; } logf("map or menu %s", open ? g_menup == 2 ? "open: player 2's, fitted into the lower half" : "open: fitted into the top half" : "closed");
    set_fitview(open); g_dirty = 0; redo_layout(w, 0); logf("%d windows to lay out again", g_dirty);
}
static int g_wins;
static void wins_walk(DWORD o, int depth) {     // "wins": the visible windows of the menu tree, with class and layout numbers
    DWORD b; int i; char nm[32]; if (depth > 8 || !is_group(o)) return;
    for (b = R(o + 0x50), i = 0; b && i < 400 && g_wins < 90; b = R(b + 0x60), i++) {
        DWORD q = R(b + 0x54); if (!q || !shown(q)) continue; nm[0] = 0; if (R(q + 4)) rdmem(R(q + 4), nm, 31); nm[31] = 0; g_wins++;
        if (is_class(q, 0x20002c)) logf("win %*s%s vt %08lx size %.0fx%.0f dirty %d in %.0f %.0f %.1f pos %.1f %.1f scale %.4f %.4f parts %lu", depth * 2, "", nm, R(q) - g_delta, RF(q + 0x22), RF(q + 0x26), *(BYTE *)(q + 0x90), RF(q + 0x46), RF(q + 0x4a), RF(q + 0x4e), RF(q + 0x76), RF(q + 0x7a), RF(q + 0x82), RF(q + 0x86), R(q + 0x32));
        else logf("win %*s%s vt %08lx class %08lx", depth * 2, "", nm, R(q) - g_delta, R(R(q + 0xc) + 0x23));
        wins_walk(q, depth + 1);
    }
}
//OPTIONS
static int menu_showing(void) {   // the map, the pause or the game over page, also before player 2 exists
    DWORD w = obj_of(gget("ZWINDOWSP1")), b, g; int i, k, ovl = 0, mouse = 0; char nm[32]; if (!w) return 0;
    if (shown(obj_of(gget("ZoneMap"))) || shown(obj_of(gget("SubZoneMap")))) return 1;
    for (b = R(w + 0x50), i = 0; b && i < 40; b = R(b + 0x60), i++) {
        DWORD o = R(b + 0x54); if (!shown(o) || !is_group(o)) continue;
        for (g = R(o + 0x50), k = 0; g && k < 60; g = R(g + 0x60), k++) { DWORD q = R(g + 0x54); if (!shown(q) || !R(q + 4)) continue; nm[0] = 0; rdmem(R(q + 4), nm, 31); nm[31] = 0; if (!strcmp(nm, "Overlay") || !strcmp(nm, "Objectives")) ovl = 1; if (!strcmp(nm, "Mouse")) mouse = 1; }      // Objectives: the second sheet of the map (owner's pad was dead there)
    }
    return ovl && mouse;
}
static int g_auto = 1;   // on by default: the owner starts the game by hand, without commands
static void auto_coop(void) {   // "auto 1": make player 2 by itself 3 s after a hero 1 with a camera and a HUD shows up
    static DWORD seen, since, done; DWORD ff = R(VA_G_FFGAME), h = ff ? R(ff + OFF_HERO_TABLE + 4) : 0, n = GetTickCount(), o;
    if (!h || R(h) != VA_VT_ZFFHERO) { seen = done = 0; return; }
    if (h != seen) { seen = h; since = n; return; }
    if (!g_auto || g_players < 2 || h == done || n - since < 3000 || R(ff + OFF_HERO_TABLE + 8)) return;
    o = R(h + 0x852); if (!o || !R(o + 0x1d0f) || !obj_of(R(h + 0x676))) return;
    { static DWORD told; if (menu_showing()) { if (told != h) { told = h; logf("auto: map or menu open, player 2 waits until it closes"); } since = n - 2500; return; } }   // splitting the screen under an open map spoils it
    done = h; logf("auto: creating player 2"); with_refs_unlocked(dup_full); with_refs_unlocked(split_screen);
}
static void at_cmd(const char *a) { int p = 0; float q[3] = {0}; if (sscanf_s(a, "%d %f %f %f", &p, &q[0], &q[1], &q[2]) == 4 && (p == 1 || p == 2) && hero_of(p)) { q[1] += 95; put_hero(p, q); } }   // at <p> <x> <y> <z>
static void hurt_cmd(int want) {   // hurt <n>: the n-th recruit of either player (P1's first) takes a deadly hit, which wounds allies
    static const char nMsg[] = "MSG_InstantDeath", nFile[] = "coop"; DWORD db = DB(), msg, a = hud_of(1), b = hud_of(2), id, act; int n; if (!a || !b) return; n = (int)R(a + 0x1fae);
    id = want < n ? R(a + 0x1dae + 4 * want) : want - n < (int)R(b + 0x1fae) ? R(b + 0x1dae + 4 * (want - n)) : 0; act = id ? obj_of(id) : 0; if (!act) { logf("hurt: no such recruit"); return; }
    msg = ((TC4)VF(db, 0x114))(db, 0, (DWORD)nMsg, 0, (DWORD)nFile, 4) & 0xffff; ((TC3)VF(act, 0x128))(act, 0, msg, 0, 0); logf("hurt: %08lx, order %lu, in P1 %d, P2 %d", id, R(act + 0x77f), in_list(a, id), in_list(b, id));
}
static void beside(int p) { float m[9], q[3] = {0}; DWORD o = p == 1 || p == 2 ? hero_of(3 - p) : 0; if (!o) return; getpos(o, m, q); q[0] += 50; q[1] += 100; put_hero(p, q); }   // to <p>: beside the other player
static void give_cmd(const char *a) {   // give <p> <item name>
    static const char nMsg[] = "MSG_GIVEITEM", nFile[] = "coop"; static char nm[48]; int p = 0; DWORD db = DB(), msg, h; nm[0] = 0; sscanf_s(a, "%d %47[^\r\n]", &p, nm, (unsigned)sizeof nm); h = p == 1 || p == 2 ? hero_of(p) : 0; if (!h || !nm[0]) return;
    msg = ((TC4)VF(db, 0x114))(db, 0, (DWORD)nMsg, 0, (DWORD)nFile, 1) & 0xffff; ((TC3)VF(h, 0x128))(h, 0, msg, (DWORD)nm, 0); logf("gave player %d '%s'", p, nm);
}
static void test_gate(void) {              // opengate: the gate nearest to player 2, through the function the game calls (power is not checked)
    DWORD ff = R(VA_G_FFGAME), n = R(ff + 0xbe5), l = ff + 0xbe9, i, g, o, best = 0, h = hero_of(2); float m[9], q[3], a[3], d, bd = 1e12f; if (!h || n > 64) { logf("test: %lu gates", n); return; } getpos(h, m, a);
    for (i = 0; i < n; i++) { g = R(l + 4 * i); o = g ? obj_of(R(g + 0x50)) : 0; if (!o) continue; getpos(o, m, q); d = (a[0]-q[0])*(a[0]-q[0]) + (a[1]-q[1])*(a[1]-q[1]) + (a[2]-q[2])*(a[2]-q[2]); if (d < bd) { bd = d; best = g; } }
    logf("test: opening gate %08lx of %lu, %.0f from player 2", best, n, sqrt(bd)); if (best) hGateOpen(best, 0, 1);
}
static int runaway_cmd(const char *b);
static void run_command(void) {
    char b[64] = {0}; DWORD got = 0; HANDLE f;
#ifdef FF_PLAYER
    f = INVALID_HANDLE_VALUE;              // no test commands in the players' build
#else
    f = CreateFileW(g_cmdpath, GENERIC_READ, 0, NULL, OPEN_EXISTING, FILE_FLAG_DELETE_ON_CLOSE, NULL);
#endif
    if (f == INVALID_HANDLE_VALUE) return;
    ReadFile(f, b, sizeof b - 1, &got, NULL); CloseHandle(f);
    logf("command: %.20s", b); if (!hero_of(1) && (!strncmp(b, "join", 4) || !strncmp(b, "kb", 2) || !strncmp(b, "kill", 4) || !strncmp(b, "items", 5) || !strncmp(b, "hands", 5) || !strncmp(b, "osd", 3) || !strncmp(b, "dump", 4))) { logf("no game running"); return; }
    if (!strncmp(b, "deaf", 4)) { g_deaf = atoi(b + 4) != 0; logf("deaf %d", g_deaf); } else if (!strncmp(b, "hurt", 4)) hurt_cmd(atoi(b + 4)); else if (!strncmp(b, "at ", 3)) at_cmd(b + 3); else if (!strncmp(b, "ride", 4)) { g_kbput = atoi(b + 4); logf("kill box ticks so far %lu; next one gets player %d", g_kbn, g_kbput); } else if (!strncmp(b, "to ", 3)) beside(atoi(b + 3)); else if (!strncmp(b, "give ", 5)) give_cmd(b + 5); else if (!strncmp(b, "sf", 2)) { g_seefilter = atoi(b + 2); logf("see filter %d", g_seefilter); } else if (!strncmp(b, "al", 2)) list_allies(b + 2); else if (!strncmp(b, "go ", 3)) go_level(b + 3); else if (!strncmp(b, "lim", 3)) { g_limit = (float)atoi(b + 3); logf("revive limit %.0f s", g_limit); } else if (!strncmp(b, "join", 4)) test_recruit(b + 4); else if (!strncmp(b, "kb", 2)) test_kbox(atoi(b + 2)); else
    if (runaway_cmd(b) || options_cmd(b)) return;
    if (!strncmp(b, "opengate", 8)) test_gate(); else if (!strncmp(b, "freed", 5)) { int k; for (k = 0; k < g_nfreed; k++) { DWORD o = obj_of(g_freed[k].id), h; float m[9], q[3] = {0}, v[3], d[3] = {0}; int j; if (!o) { logf("freed %08lx: gone", g_freed[k].id); continue; } getpos(o, m, q); for (j = 1; j < 3; j++) if ((h = hero_of(j)) != 0) { getpos(h, m, v); d[j] = (float)sqrt((v[0]-q[0])*(v[0]-q[0]) + (v[1]-q[1])*(v[1]-q[1]) + (v[2]-q[2])*(v[2]-q[2])); } logf("freed %08lx at %.0f %.0f %.0f: %.0f from player 1, %.0f from player 2", g_freed[k].id, q[0], q[1], q[2], d[1], d[2]); } } else if (!strncmp(b, "god", 3)) { *(float *)(0x006FFA60u + g_delta) = (float)atoi(b + 3); logf("test: god %d", atoi(b + 3)); } else if (!strncmp(b, "graph", 5)) { g_graphon = atoi(b + 5); logf("sound: skip the room graph %d", g_graphon); } else if (!strncmp(b, "sndtrace", 8)) { g_trace = atoi(b + 8); logf("sound trace %d", g_trace); } else if (!strncmp(b, "water", 5)) { g_wateron = atoi(b + 5); logf("water: player 2 counts %d", g_wateron); } else if (!strncmp(b, "area", 4)) { g_areaon = atoi(b + 4); logf("area: player 2 counts %d", g_areaon); } else if (!strncmp(b, "track", 5)) { g_trackon = atoi(b + 5); logf("soldiers: awake near player 2 %d, woken %lu, kept %lu", g_trackon, g_woken, g_kept); } else if (!strncmp(b, "snipers", 7)) snipers_cmd(); else if (!strncmp(b, "cars", 4)) cars_cmd(); else if (!strncmp(b, "meet", 4)) car_meet((float)atoi(b + 4)); else if (!strncmp(b, "hp ", 3)) { int p = 0, v = 0; if (sscanf(b + 3, "%d %d", &p, &v) == 2 && (p == 1 || p == 2) && hero_of(p)) { *(float *)(hero_of(p) + 0x7ff) = (float)v; logf("test: player %d hp %d", p, v); } } else if (!strncmp(b, "car ", 4)) { g_caron = atoi(b + 4); logf("cars push player 2: %d", g_caron); } else if (!strncmp(b, "scripts", 7)) scripts_cmd(); else if (!strncmp(b, "snd", 3)) { g_sndon = atoi(b + 3); logf("sound for player 2: %d, moved so far %lu", g_sndon, g_smtotal); } else if (!strncmp(b, "spec ", 5)) { int p = atoi(b + 5); if ((p == 1 || p == 2) && hero_of(p) && is_dead(hero_of(p))) g_left[p] = 0.01f; } else if (!strncmp(b, "mark", 4)) diag_mark("test"); else if (!strncmp(b, "boom", 4)) { static BYTE fake[0x1500]; ((TCX1)(0x006107E0u + g_delta))((DWORD)fake, 0, 0xc4a3435eu); } else if (!strncmp(b, "speed", 5)) { *(float *)(R(VA_G_ENGINE) + 0x1b40) = (float)atof(b + 5); logf("speed %s", b + 5); } else
    if (!strncmp(b, "fit", 3)) { g_fit = atoi(b + 3); logf("fit mode %d", g_fit); } else if (!strncmp(b, "wins", 4)) { g_wins = 0; wins_walk(obj_of(gget("ZWINDOWSP1")), 0); } else if (!strncmp(b, "win ", 4)) win_info(b + 4); else if (!strncmp(b, "kill", 4)) kill_hero(atoi(b + 4)); else if (!strncmp(b, "auto", 4)) { g_auto = atoi(b + 4); if (g_auto && deaf()) { g_players = 2; dev_scan(1); } logf("auto co-op %d", g_auto); } else if (!strncmp(b, "rect", 4)) set_rect(b + 4); else if (!strncmp(b, "osd", 3)) osd_info(); else if (!strncmp(b, "items", 5)) show_items(); else if (!strncmp(b, "off", 3)) { sscanf_s(b + 3, "%f %f %f", &g_off[0], &g_off[1], &g_off[2]); logf("offset %.1f %.1f %.1f", g_off[0], g_off[1], g_off[2]); } else if (!strncmp(b, "trace", 5)) mv_trace(atoi(b + 5)); else if (!strncmp(b, "hands", 5)) show_hands(); else if (!strncmp(b, "pad", 3)) pad_script(b + 3); else if (!strncmp(b, "coop", 4)) { with_refs_unlocked(dup_full); with_refs_unlocked(split_screen); } else if (!strncmp(b, "split", 5)) with_refs_unlocked(split_screen); else if (!strncmp(b, "dup2", 4)) with_refs_unlocked(dup_full); else if (!strncmp(b, "events", 6)) show_events(); else if (!strncmp(b, "tree", 4)) show_tree(); else if (!strncmp(b, "dup", 3)) with_refs_unlocked(dup_hero); else if (!strncmp(b, "dump", 4)) dump(); else if (!strncmp(b, "key", 3)) { unsigned sc = 0, ms = 100; sscanf_s(b + 3, "%x %u", &sc, &ms); if (sc && sc < 256) key_press((BYTE)sc, ms); logf("key %02x %ums (kb reads so far %lu)", sc, ms, g_kbreads); } else logf("unknown command");
}

typedef BOOL(WINAPI *PEEK)(LPMSG, HWND, UINT, UINT, UINT);
static PEEK g_realPeek;
// Player 2's pad drives the menus too (owner: "player 2 should also open the menu, leave, choose the map"): Start = Esc, and while a menu or the map is open
// cross or left stick = arrows, A = Enter, B = Esc. At the rebel base's map X = the "view map" key. Start with Select stays the error mark.
static int start_pads(PADST *st) {         // start menu: every connected pad works, nobody has been told yet which is theirs
    int d, k = 0; PADST a; memset(st, 0, sizeof *st); if (pl_read(1, &a) && g_scriptuntil[1]) { *st = a; return 1; } if (deaf()) return 1;
    for (d = D_X1; d < D_END; d++) if ((g_have & (1u << d)) && dev_read(d, &a)) { st->btn |= a.btn; if (abs(a.lx) > abs(st->lx)) st->lx = a.lx; if (abs(a.ly) > abs(st->ly)) st->ly = a.ly; k++; } return k;
}
static void menu_pad(void) {
    static DWORD last, seen; static WORD wass[3] = {0xffff, 0xffff, 0xffff}; static int open, both[3]; PADST st; DWORD n = GetTickCount(); WORD b, e, was; int p, sm;
    if (n - last < 15) return; last = n; sm = start_menu(); if (!sm && !hero_of(1)) { wass[1] = wass[2] = 0xffff; g_menuopen = 0; return; } if (sm) dev_scan(0); if (n - seen > 100) { seen = n; open = g_menuopen = sm || menu_showing(); }
    for (p = 1; p < 3; p++) {
        was = wass[p]; if (sm ? p == 2 : !hero_of(p) || !on_pad(p)) { wass[p] = 0xffff; continue; }
        if (sm) start_pads(&st); else if (!pl_read(p, &st)) memset(&st, 0, sizeof st); b = st.btn;
        if (open && !(b & 15)) { if (st.ly > 20000) b |= 1; else if (st.ly < -20000) b |= 2; else if (st.lx < -20000) b |= 4; else if (st.lx > 20000) b |= 8; }
        wass[p] = b; if (was == 0xffff) continue; e = (WORD)(b & ~was);
        if (sm) { if (e & 0x10) e |= 0x1000; }
        else { if ((b & 0x30) == 0x30) both[p] = 1; if ((was & 0x10) && !(b & 0x10) && !both[p]) { logf("pad of player %d: menu key", p); if (!open) g_popen[p] = n; key_press(0x01, 80); } if (!(b & 0x30)) both[p] = 0; }
        if (open) { if (e & 1) key_press(0xC8, 60); if (e & 2) key_press(0xD0, 60); if (e & 4) key_press(0xCB, 60); if (e & 8) key_press(0xCD, 60); if (e & 0x1000) key_press(0x1C, 60); if (e & 0x2000) { if (g_optpage) opt_leave(1); else key_press(0x01, 60); } if (e & 0x300f) logf("pad of player %d: menu button %x", p, e); }
        else if (e & 0x4000) { if (p == 2 || n - g_mapin[p] < 300) g_popen[p] = n; if (n - g_mapin[p] < 300) { logf("pad of player %d: view map", p); key_press(0x12, 80); } }
    }
}
static BOOL WINAPI hookPeek(LPMSG m, HWND w, UINT a, UINT b, UINT r) {
    static DWORD last; static int busy; DWORD now = GetTickCount();
    if (GetCurrentThreadId() == g_mainthread) { key_tick(); if (!busy) { early_options(); start_tick(); menu_pad(); menu_cam(); options_tick(); movie_tick(); } }
    if (!busy && GetCurrentThreadId() == g_mainthread && now - last > 100) { busy = 1; last = now; run_command(); auto_coop(); menu_fit(); inv_restore_tick(); diag_tick(); busy = 0; }
    return g_realPeek(m, w, a, b, r);
}
static int patch_peek(void) {
    DWORD *slot = (DWORD *)VA_IAT_PEEK, old; HMODULE u = GetModuleHandleW(L"user32.dll");
    g_realPeek = u ? (PEEK)GetProcAddress(u, "PeekMessageA") : NULL;
    if (!g_realPeek || R((DWORD)slot) != (DWORD)g_realPeek) { logf("PeekMessageA slot mismatch"); return 0; }
    if (!VirtualProtect(slot, 4, PAGE_READWRITE, &old)) return 0;
    *slot = (DWORD)hookPeek; VirtualProtect(slot, 4, old, &old);
    logf("PeekMessageA hooked"); return 1;
}
