// ==== co-op rules of 2026-12-19: HUD size, inventories, revive limit, spectator, recruits with one owner ====
static DWORD hero_of(int p) { DWORD ff = R(VA_G_FFGAME), h = ff ? R(ff + OFF_HERO_TABLE + 4 * p) : 0; return h && R(h) == VA_VT_ZFFHERO ? h : 0; }
static int g_blastdbg; static float g_left[3]; static int g_out[3], g_wasdead[3], g_spec[3]; static DWORD g_restoreat[3], g_outsince[3];
#define REVIVE_SECONDS 30.0f
static float g_limit = REVIVE_SECONDS;

// --- HUD pieces (CSprite2D, CSpriteBorder2D) read the screen size once, into +0xc3/+0xc7, and keep it: player 1's stayed 720 high ---
#define VA_VT_SPRITE2D (0x006B8114u + g_delta)
#define VA_VT_BORDER2D (0x006B813Cu + g_delta)
static int sprite_forget(DWORD w) {
    DWORD v = R(w); if (v != VA_VT_SPRITE2D && v != VA_VT_BORDER2D) return 0;
    *(float *)(w + 0xc3) = 0.0f; *(float *)(w + 0xc7) = 0.0f; *(BYTE *)(w + 0xa6) = 1; return 1;
}
static int sprites_forget(DWORD d) {
    static const WORD lists[3] = { 0x659, 0x665, 0x671 }; int i, k, n = 0; DWORD a, e, w;
    for (i = 0; i < 3; i++) for (a = R(d + lists[i]), e = R(d + lists[i] + 4); a && a < e && e - a < 4096; a += 4) {
        w = R(a); if (!w) continue; if (sprite_forget(w)) { n++; continue; }
        if (R(w) == 0x006B8164u + g_delta) n += sprite_forget(R(w + 0x15));       // message box: its frame
        else if (R(w) != 0x006B80F4u + g_delta) for (k = 4; k < 0x60; k++) { DWORD q = R(w + k); if (q > 0x10000 && (R(q) == VA_VT_SPRITE2D || R(q) == VA_VT_BORDER2D)) n += sprite_forget(q); }
    }
    return n;
}

// --- level restart: player 2 gets what he had when the level started ---
static INVSET g_start2; static char g_startscene[96];
static struct { DWORD car, t; float p[3], v[3]; } g_cars[16]; static int g_ncars;       // test command "cars"
static struct { float now[3], old[3]; int n; } g_trail[3];                              // two places, 120 units apart, where each player stood
static struct { int on; float yaw, pitch, c[3]; } g_fly[3];                              // free camera of a fallen player
static struct { DWORD id; int p; } g_freed[64]; static int g_nfreed;                    // prisoners and who freed them
static struct { DWORD id; BYTE sees[3]; } g_sees[200]; static int g_nsees;               // which player each actor sees
static void scene_name(char *b) { DWORD e = R(VA_G_ENGINE), p = e ? R(e + 0x2a3) : 0; memset(b, 0, 96); if (p) rdmem(p, b, 95); }
static DWORD g_chpair;                     // player 2 the shared charisma belongs to; a restart can reuse his address
static void level_started(void) {          // called before player 2 gets his things
    char now[96]; int i; scene_name(now); g_chpair = 0;
    g_nsees = 0; g_nfreed = 0; g_ncars = 0; memset(g_trail, 0, sizeof g_trail); memset(g_fly, 0, sizeof g_fly);
    for (i = 0; i < 3; i++) { g_left[i] = g_limit; g_out[i] = g_wasdead[i] = g_spec[i] = 0; g_restoreat[i] = 0; }
    g_restart = g_start2.n && now[0] && !strcmp(now, g_startscene); if (g_restart) { memcpy(&g_inv2, &g_start2, sizeof g_inv2); logf("restart of %s: player 2 gets his %d things from the level start", now, g_inv2.n); }
}
static void level_remember(void) {         // called after he got them
    scene_name(g_startscene); memcpy(&g_start2, &g_inv2, sizeof g_start2); logf("level start: %d things kept for a restart of %s", g_start2.n, g_startscene);
}

// --- icon above a fallen player: the one wounded allies have (type 8 'amWounded'), through the HUD's own per-frame list ---
static void fallen_icon(DWORD hero, float *pos) {
    DWORD o = R(hero + 0x852), n = o ? R(o + 0x1cff) : 0, e; if (!o || n >= 250) return;
    e = o + 0x4ff + n * 0x18; *(float *)e = pos[0]; *(float *)(e + 4) = pos[1] + 60.0f; *(float *)(e + 8) = pos[2];
    *(DWORD *)(e + 12) = 8; *(float *)(e + 16) = 1.0f; *(DWORD *)(e + 20) = 0xffffffff; *(DWORD *)(o + 0x1cff) = n + 1;
}
static const char *live_text(int slot, const char *s) {   // the prompt is rebuilt only when the text's address changes: a new text goes to the other buffer
    static char b[6][2][64]; static int cur[6]; if (strcmp(b[slot][cur[slot]], s)) { cur[slot] ^= 1; strcpy_s(b[slot][cur[slot]], 64, s); } return b[slot][cur[slot]];
}
static int secs(float t) { return t <= 0 ? 0 : (int)(t + 0.99f); }
static void say(DWORD h, const char *text) {   // the use prompt, only when no other action is offered (nearest action wins)
    if (R(h + 0x9d7)) return; *(DWORD *)(h + 0x9d7) = 0x11; *(DWORD *)(h + 0x9df) = (DWORD)text;
}

// --- spectator: a player who was not revived in time sees what the other sees, or an ally from the same side ---
static int p2_read(PADST *st);
static TC0 o_follow;
static int spec_allies(DWORD mate, DWORD *ids, int max) {
    DWORD o = R(mate + 0x852), i, n = o ? R(o + 0x1fae) : 0; int k = 0;
    for (i = 0; i < n && i < 12 && k < max; i++) { DWORD a = obj_of(R(o + 0x1dae + 4 * i)); if (a && !(((TC0)VF(a, 0x438))(a, 0) & 0xff)) ids[k++] = R(o + 0x1dae + 4 * i); }
    return k;
}
static int spec_next(int p) {              // player 1: space or left click; player 2: R1
    static int was[3]; int now = 0, r; PADST st; memset(&st, 0, sizeof st);
    if (on_pad(p)) now = pl_read(p, &st) && (st.btn & 0x200);
    else {
        typedef SHORT(WINAPI *GAK)(int); static GAK f; if (!f) f = (GAK)GetProcAddress(GetModuleHandleW(L"user32.dll"), "GetAsyncKeyState");
        now = g_held[0x39] || (!deaf() && in_front() && f && ((f(0x20) & 0x8000) || (f(1) & 0x8000)));
        if (!now && pl_read(p, &st)) now = (st.btn & 0x200) != 0;
    }
    r = now && !was[p]; was[p] = now; return r;
}
static int menu_cam(void);
static void spec_camera(int p, DWORD h, DWORD mate) {
    DWORD fc = R(h + 0x84e), from = R(mate + 0x84e), b, a; DWORD ids[12]; float m[9], c[3], hm[9], hp[3] = {0}, ap[3] = {0}; int n;
    if (!fc || !from || fc == from) return;
    b = R(from + 8); if (!rdmem(b, m, 36) || !rdmem(b + 0x24, c, 12)) return;
    n = spec_allies(mate, ids, 12); if (g_spec[p] > n) g_spec[p] = 0;
    if (g_spec[p] > 0 && (a = obj_of(ids[g_spec[p] - 1])) != 0) { getpos(mate, hm, hp); getpos(a, hm, ap); c[0] += ap[0] - hp[0]; c[1] += ap[1] - hp[1]; c[2] += ap[2] - hp[2]; }
    ((TC2)VF(fc, 0x74))(fc, 0, (DWORD)m, (DWORD)c);
}
// Free camera (view -1): mouse or right stick turns it, W A S D or left stick flies it, shift or L2 goes faster. A camera's matrix: row 0 = where it looks, row 1 = up, row 2 = its side.
double __cdecl sin(double); double __cdecl cos(double); double __cdecl atan2(double, double);
static int key_down(BYTE sc, int vk) {
    typedef SHORT(WINAPI *GAK)(int); static GAK f; if (!f) f = (GAK)GetProcAddress(GetModuleHandleW(L"user32.dll"), "GetAsyncKeyState");
    return g_held[sc] || (!deaf() && in_front() && f && (f(vk) & 0x8000));
}
// The game's own line test against the level (engine+0x1aa3 -> +0x1c, slot 0x30, as the hero's code calls it): how much of the way d from a is free, 0..1.
static float ray_free(const float *a, const float *d) {
    typedef DWORD(__fastcall *RAY)(DWORD, DWORD, void *, DWORD, const float *, const float *, DWORD, DWORD, DWORD, DWORD); float r[64]; DWORD w = R(R(VA_G_ENGINE) + 0x1aa3), o = w ? R(w + 0x1c) : 0;
    memset(r, 0, sizeof r); r[0] = 1.0f; if (!o || !((((RAY)VF(o, 0x30))(o, 0, r, 0, a, d, 0, 4, 1, 0)) & 0xff)) return 1.0f; return r[0] >= 0.0f && r[0] <= 1.0f ? r[0] : 1.0f;
}
static void fly_by(float *c, int axis, float by) {             // along one axis, stopping 25 units before a wall, floor or roof: so it slides along them
    float d[3] = {0}, a = (float)fabs(by), t, ok; if (a < 0.0001f) return; d[axis] = by > 0 ? a + 25.0f : -(a + 25.0f); t = ray_free(c, d); ok = t * (a + 25.0f) - 25.0f; if (t >= 1.0f) ok = a; if (ok <= 0.0f) return; if (ok > a) ok = a;
    c[axis] += by > 0 ? ok : -ok;
}
static void free_camera(int p, DWORD h) {
    DWORD fc = R(h + 0x84e), b, eng = R(VA_G_ENGINE); float m[9], dt, dx = 0, dy = 0, go = 0, side = 0, v, cp, sp, cy, sy; PADST st; int fast, pad; if (!fc) return; b = R(fc + 8);
    if (!g_fly[p].on) {
        float hm[9]; if (!rdmem(b, m, 36)) return; getpos(h, hm, g_fly[p].c);   // starts above the fallen player, level with the ground; the game's camera may be looking straight down there
        g_fly[p].yaw = fabs(m[1]) > 0.8 ? (m[1] < 0 ? (float)atan2(m[3], m[5]) : (float)atan2(-m[3], -m[5])) : (float)atan2(m[0], m[2]); g_fly[p].pitch = -0.35f; g_fly[p].on = 1;
        fly_by(g_fly[p].c, 1, 170.0f); fly_by(g_fly[p].c, 0, -220.0f * (float)sin(g_fly[p].yaw)); fly_by(g_fly[p].c, 2, -220.0f * (float)cos(g_fly[p].yaw)); logf("free camera of player %d starts at %.0f %.0f %.0f", p, g_fly[p].c[0], g_fly[p].c[1], g_fly[p].c[2]);
    }
    dt = RF(eng + 0x48); if (!(dt > 0.0f)) dt = 0.0f; if (dt > 0.1f) dt = 0.1f;
    memset(&st, 0, sizeof st); pad = pl_read(p, &st); fast = pad && st.lt > 60;
    if (pad) { dx = look(st.rx) * 900.0f * dt; dy = -look(st.ry) * 600.0f * dt; go = look(st.ly); side = look(st.lx); }
    if (!on_pad(p) && !g_fitviewon()) {
        if (!deaf()) { dx += RF(eng + 0x9f3); dy += RF(eng + 0x9f7); }
        go += (float)(key_down(0x11, 'W') - key_down(0x1f, 'S')); side += (float)(key_down(0x20, 'D') - key_down(0x1e, 'A')); fast |= key_down(0x2a, 0x10);
    }
    g_fly[p].yaw += dx * 0.003f; g_fly[p].pitch -= dy * 0.003f; if (g_fly[p].pitch > 1.4f) g_fly[p].pitch = 1.4f; if (g_fly[p].pitch < -1.4f) g_fly[p].pitch = -1.4f;
    cp = (float)cos(g_fly[p].pitch); sp = (float)sin(g_fly[p].pitch); cy = (float)cos(g_fly[p].yaw); sy = (float)sin(g_fly[p].yaw);
    m[0] = cp * sy; m[1] = sp; m[2] = cp * cy; m[6] = cy; m[7] = 0.0f; m[8] = -sy;
    m[3] = m[1] * m[8]; m[4] = m[2] * m[6] - m[0] * m[8]; m[5] = -m[1] * m[6]; v = (fast ? 2200.0f : 800.0f) * dt;
    fly_by(g_fly[p].c, 0, (m[0] * go + m[6] * side) * v); fly_by(g_fly[p].c, 1, m[1] * go * v); fly_by(g_fly[p].c, 2, (m[2] * go + m[8] * side) * v);
    { float t[9], b1[3], b2[3], low; DWORD mate = hero_of(3 - p); getpos(h, t, b1); low = b1[1]; if (mate) { getpos(mate, t, b2); if (b2[1] < low || low < b2[1] - 600.0f) low = b2[1]; }   // the line test did not stop it at the floor (test of 2026-12-19): never below the lower player
      if (g_fly[p].c[1] < low + 60.0f) g_fly[p].c[1] = low + 60.0f; }
    ((TC2)VF(fc, 0x74))(fc, 0, (DWORD)m, (DWORD)g_fly[p].c);
}
static DWORD __fastcall hFollow(DWORD ev, DWORD edx) {
    int p; { DWORD h = hero_of(2); if (h && g_fitviewon() && R(ev + 0x44) == R(h + 0x84e)) { if (menu_cam()) return 0; } }
    for (p = 1; p <= 2; p++) if (g_out[p]) { DWORD h = hero_of(p), m = hero_of(3 - p); if (h && m && R(ev + 0x44) == R(h + 0x84e) && !is_dead(m)) { if (g_spec[p] < 0) free_camera(p, h); else { g_fly[p].on = 0; spec_camera(p, h, m); } return 0; } }
    return o_follow(ev, edx);
}

// --- a player who cannot get out: hold R3 (player 2) or F8 (player 1) for 2 s to go where the partner just walked; C01A: the burning hole under the blown-up stairs lets go by itself ---
static void put_hero(int p, float *pos);
static float apart(const float *a, const float *b) { float x = a[0] - b[0], y = a[1] - b[1], z = a[2] - b[2]; return (float)sqrt(x * x + y * y + z * z); }
// --- runaway guard: in C08C, after he placed the C4, player 2 walked faster and faster until his place was no number any more, and the game stopped at 0x004e5842
// (2026-12-19 21:16, cause unknown). Three frames in a row faster than 6000 a second (a run is about 1000, twice that at double speed), or a broken place or heading:
// write down the last frames and put him back where he stood half a second or more before. One single jump (a script, a lift, our own moves) is left alone ---
typedef struct { float m[9], c[3]; double t; float speed, turn, v[3]; DWORD flags, mv, mvvt, on; BYTE ride; } RUNREC;
static RUNREC g_run[3][64], g_good[3][2]; static int g_runn[3], g_fast[3], g_ngood[3]; static DWORD g_runh[3], g_saved;
static int sane3(const float *v, int n) { int i; for (i = 0; i < n; i++) if (!(v[i] > -1e6f && v[i] < 1e6f)) return 0; return 1; }
// A hero moves along with what he stands on. The binoculars and the C4 have a hidden box ("PosBox_Hand") that counts as floor (flag 0x20 at base +0x3c) and gets switched on in the hand:
// player 2 stood on the box in his own hand, it moved with him, he moved with it, faster every frame, through the walls and out of the map (C08C, C08E, 2026-12-19). In a hand it is no floor ---
static float g_redpart = 0.55f; static int g_carrieron = 1; static DWORD g_selfcarry;
static void hand_no_floor(int p, DWORD h) {
    DWORD o = ((TC0)VF(h, 0x504))(h, 0), b, x, f; int k = 0; if (!g_carrieron || !o) return;
    for (b = R(o + 0x50); b && k < 8; b = R(b + 0x60), k++) { if (!(x = R(b + 0x54)) || !((f = R(R(x + 8) + 0x3c)) & 0x20)) continue;
        if (g_selfcarry++ < 12) { const char *w = item_name(o); logf("hand: '%s' of player %d has a piece that counts as floor (flags %08lx), switched off", w ? w : "?", p, f); } *(DWORD *)(R(x + 8) + 0x3c) = f & ~0x20u; }
}
static void show_itemflags(int p) { DWORD ids[32], h = hero_of(p), b, o, hand; int i, n, k; if (!h) return; hand = ((TC0)VF(h, 0x504))(h, 0); n = item_ids(h, ids, 32); for (i = 0; i < n; i++) { if (!(o = obj_of(ids[i]))) continue; describe(o == hand ? "item HAND" : "item", o); for (b = R(o + 0x50), k = 0; b && k < 6; b = R(b + 0x60), k++) if (R(b + 0x54)) describe("item    part", R(b + 0x54)); } }
// --- fighters who wait in the sewer (groups "SewerFighters" / "FromSewer", C08A to C08E) ---
static void defs_cmd(void); static DWORD child_named(DWORD o, const char *name); static void __fastcall hHeal(DWORD h, DWORD edx, DWORD actor); static DWORD g_defs[32]; static int g_ndefs;
static DWORD g_wait[40]; static int g_nwait; static int in_list(DWORD hud, DWORD id); static int knows_actor(DWORD hud, DWORD id); static DWORD hud_of(int p);
static void sew_walk(DWORD o, int depth, int in) {
    DWORD b, x; char nm[48]; int k = 0; for (b = R(o + 0x50); b && k < 3000; b = R(b + 0x60), k++) { if (!(x = R(b + 0x54)) || !R(x + 4)) continue; memset(nm, 0, sizeof nm); rdmem(R(x + 4), nm, 47);
        if (in) { if (R(x) == 0x006ADF70u + g_delta) { if (g_nwait < 40) g_wait[g_nwait++] = x; } else if (depth < 8) sew_walk(x, depth + 1, 1); }
        else if (!strncmp(nm, "VentFighter", 11)) sew_walk(x, depth + 1, 1); else if (depth < 7 && R(x + 0x50)) sew_walk(x, depth + 1, 0); }
}
static void sew_find(void) { DWORD o = hero_of(1), p; g_nwait = 0; while (o && (p = parent_of(o)) != 0) o = p; if (o) sew_walk(o, 0, 0); }
static void sew_list(void) { int i; float m[9], q[3]; DWORD a; char nm[32]; sew_find(); for (i = 0; i < g_nwait; i++) { a = g_wait[i]; q[0] = q[1] = q[2] = 0; getpos(a, m, q); memset(nm, 0, sizeof nm); rdmem(R(parent_of(a) + 4), nm, 31);
    logf("sewer: %2d %08lx id %08lx '%s' at %.0f %.0f %.0f flags %08lx order %lu leader %08lx knows P1 %d P2 %d team %08lx", i, a, id_of(a), nm, q[0], q[1], q[2], R(R(a + 8) + 0x3c), R(a + 0x77f), R(a + 0x92e), knows_actor(hud_of(1), id_of(a)), hud_of(2) ? knows_actor(hud_of(2), id_of(a)) : 0, R(a + 0x54)); } logf("sewer: %d fighters", g_nwait); }
static void sew_call(DWORD a, int p, const float *q) {                                 // the same message as the game's own script (C08_SewerRecruitSpawn)
    static const char nSpawn[] = "Msg_SpawnAtPosDir"; static DWORD d[9]; float *v = (float *)d; DWORD h = hero_of(p); if (!h) return;
    d[0] = (DWORD)nSpawn; v[1] = q[0]; v[2] = q[1]; v[3] = q[2]; v[4] = 0.4f; v[5] = 0; v[6] = 0.3f; v[7] = -150.0f; d[8] = 1;
    ((TC3)VF(h, 0x12c))(h, 0, id_of(a), R(hud_of(p) + 0x1d2d) & 0xffff, (DWORD)d);
}
static void sew_send(int i, int p) { float m[9], q[3] = {0}; DWORD h = hero_of(p); sew_find(); if (!h || i < 0 || i >= g_nwait) return; getpos(h, m, q); q[0] += 120; logf("sewer: send %d out beside player %d (%.0f %.0f %.0f)", i, p, q[0], q[1], q[2]); sew_call(g_wait[i], p, q); }
static int g_sewcopy; static float g_hole[3]; static DWORD g_holeat;
static void sew_order(DWORD a, DWORD data) {               // the order to come out carries the place of the hole
    char b[20]; DWORD *d = (DWORD *)data; b[0] = 0; if (data > 0x10000 && rdmem(data, b, 4) && d[0] > 0x10000 && rdmem(d[0], b, 18) && !memcmp(b, "Msg_SpawnAtPosDir", 18)) { static int told; rdmem(data + 4, g_hole, 12); g_holeat = GetTickCount(); if (told++ < 40) logf("sewer: %08lx is called out at %.0f %.0f %.0f", a, g_hole[0], g_hole[1], g_hole[2]); }
}
// A copied actor has no script, so it does nothing. The script engine's loader (006b83bc +0x3c: name, start values, object id) asks the start values
// by name; a sewer fighter's script asks two: rInitialFormationLeader (0) and iRank (-1).
static char g_sewname[96] = "scripts\\AllLevels\\friendly.sdl"; static DWORD g_loadscript; static int g_ventest;
static DWORD __fastcall hLoadScript(DWORD self, DWORD e, DWORD name, DWORD data, DWORD id) {
    DWORD o, g; char nm[16]; nm[0] = 0; if (g_ventest && name) { char b[96] = {0}; rdmem(name, b, 95); if (strstr(b, "SewerRecruit")) { DWORD lc = obj_of(gget("LevelController")), db = DB(), m = ((TC4)VF(db, 0x114))(db, 0, (DWORD)"SETMISSIONVAR", 0, (DWORD)"coop", 3) & 0xffff; if (lc) ((TC3)VF(lc, 0x128))(lc, 0, m, (DWORD)"C08A_Vent", 0); logf("test: C08A_Vent set on %08lx while %s loads", lc, b); } }
    if (id && name && (o = obj_of(id)) != 0 && R(o) == 0x006ADF70u + g_delta && (g = parent_of(o)) != 0 && R(g + 4) && rdmem(R(g + 4), nm, 11) && !strncmp(nm, "VentFighter", 11) && rdmem(name, g_sewname, 95)) logf("sewer: script '%s'", g_sewname);
    return ((TC3)g_loadscript)(self, e, name, data, id);
}
static void sew_script(DWORD a, DWORD o) {
    DWORD eng = R(0x007003a4u + g_delta), fac = R(0x007003a8u + g_delta), gd = R(o + 0x10), p, x, y, d, id = id_of(o);
    if (!eng || !gd || R(gd + 0x1c) || !g_sewname[0]) { logf("sewer: no script for %08lx (%08lx %08lx '%s')", o, eng, gd, g_sewname); return; }
    g_step = "sewer script"; d = ((TC0)VF(eng, 0x54))(eng, 0); if (!d) return;   // the same steps as the game's own (0045d3a0)
    ((TC4)VF(fac, 0x40))(fac, 0, id, (DWORD)"Geom_If", (DWORD)"<ThisGeomRef>", d);
    ((TC2)VF(d, 0x24))(d, 0, (DWORD)"iRank", 0xffffffffu); if (((TC1)VF(d, 0))(d, 0, (DWORD)"iRank") != 0xffffffffu) logf("sewer: rank not taken");
    p = ((TC3)VF(eng, 0x3c))(eng, 0, (DWORD)g_sewname, d, id); ((TC1)VF(eng, 0x58))(eng, 0, d); if (!p) { logf("sewer: script not loaded"); return; }
    x = (DWORD)((ALLOC)VA_FN_ALLOC)(8); y = (DWORD)((ALLOC)VA_FN_ALLOC)(0x10); *(DWORD *)y = 0; *(DWORD *)(y + 4) = p; *(DWORD *)(y + 8) = 0; *(DWORD *)(y + 12) = 0;
    *(DWORD *)x = 1; *(DWORD *)(x + 4) = y; *(DWORD *)(gd + 0x1c) = x;
    g_step = "sewer script start"; ((TC1)VF(eng, 0x44))(eng, 0, p); logf("sewer: script %08lx started on %08lx", p, o);
}
// Each player's HUD holds a table of the actors who can join, filled when the level loads (0x00599f10): add the copy the same way
static void sew_know(DWORD hud, DWORD o) {
    typedef void(__fastcall *PUSH)(DWORD, DWORD, DWORD, DWORD); DWORD tab = hud + 0x1da2, e, x, first = R(tab), id = id_of(o); static DWORD slot; int i; if (knows_actor(hud, id)) return;
    e = (DWORD)((ALLOC)VA_FN_ALLOC)(0x1c); memset((void *)e, 0, 0x1c); *(DWORD *)e = id; *(DWORD *)(e + 4) = o;
    x = (DWORD)((ALLOC)VA_FN_ALLOC)(0x10); ((TC0)(0x005B7DD0u + g_delta))(x, 0); *(DWORD *)x = o; if (first && first < R(tab + 4)) *(DWORD *)(x + 0xc) = R(R(R(first) + 8) + 0xc); *(DWORD *)(e + 8) = x;
    for (i = 0; i < 3; i++) { x = (DWORD)((ALLOC)VA_FN_ALLOC)(0x29); ((TC2)(0x005B7B90u + g_delta))(x, 0, i ? 3 : 2, 0x40400000u); *(DWORD *)(e + 0xc + 4 * i) = x; }
    if (R(tab + 4) != R(tab + 8)) { *(DWORD *)R(tab + 4) = e; *(DWORD *)(tab + 4) += 4; } else { slot = e; ((PUSH)(0x005FE3B0u + g_delta))(tab, 0, R(tab + 4), (DWORD)&slot); }
}
static struct { int ready, total, out, want, sent, sim; DWORD ids[40], seen[40], last, next, first, firstat; float pos[3]; struct { DWORD id, at; int given; } mine[16]; } g_sew; static int g_sewon = 1, g_sewnew = 1;
static DWORD g_sewmade;
static void sew_copy(void) {                                      // one more waiting fighter: a copy of one of them, with the group that holds him
    static char nm[24]; DWORD a, g, c, n = 0, b, v, t; int i; g_sewmade = 0; a = 0; for (i = 0; i < 40 && !a && g_sew.total; i++) a = obj_of(g_sew.ids[(g_sewcopy + i) % g_sew.total]); if (!a) return; g = parent_of(a); sprintf_s(nm, sizeof nm, "VentFighterP2_%02d", ++g_sewcopy);
    g_step = "sewer copy"; c = ((TC5)VF(g, 0x1b8))(g, 0, parent_of(g), 0, (DWORD)nm, 0, 1);
    if (c) for (b = R(c + 0x50); b && !n; b = R(b + 0x60)) if (R(b + 0x54) && R(R(b + 0x54)) == 0x006ADF70u + g_delta) n = R(b + 0x54);
    if (!n) { logf("sewer: no copy of %08lx (%08lx)", g, c); g_step = "idle"; return; }
    g_step = "sewer anims"; for (i = 0; i < 5; i++) if ((v = R(a + 0x49a + 4 * i)) != 0) ((TC1)VF(n, 0x5a4))(n, 0, v);                // shared tables of the level; a copy starts without them
    if (!R(n + 0x54) && (b = R(a + 0x54)) != 0) { t = (DWORD)((ALLOC)VA_FN_ALLOC)(0x18); ((TC2)VA_FN_TEAMCTOR)(t, 0, n, R(b + 4)); *(DWORD *)(n + 0x54) = t; *(DWORD *)(t + 8) = R(b + 8); *(DWORD *)(t + 0xc) = R(b + 0xc); }
    *(DWORD *)(n + 0x7a0) = R(a + 0x7a0); for (i = 0x792; i <= 0x79a; i += 4) *(DWORD *)(n + i) = R(a + i); *(DWORD *)(n + 0x73a) = R(a + 0x73a); *(DWORD *)(n + 0x492) = R(a + 0x492);                        // health; weapon templates: the game makes the weapons from them (0x0059f1a0)
    if (!R(n + 0x92e)) *(DWORD *)(n + 0x92e) = hero_of(2) ? hero_of(2) : hero_of(1);                                           // the leader, read for every footstep
    g_step = "sewer init"; ((TC0)VF(c, 0x1c8))(c, 0); if (!R(n + 0x92e)) *(DWORD *)(n + 0x92e) = hero_of(2) ? hero_of(2) : hero_of(1); g_step = "sewer init2"; if (!R(n + 0x8ee) && obj_of(R(n + 0x73a))) ((TC0)VF(n, 0x158))(n, 0);   /* 0x0059e350: the second start, skipped for copies: who watches him, his weapons */ sew_script(a, n);
    g_step = "sewer lists"; sew_know(hud_of(1), n); if (hud_of(2)) sew_know(hud_of(2), n); vis_register(n); g_sewmade = n; g_step = "idle";
    logf("sewer: copy %s of %08lx is %08lx id %08lx weapon %08lx (template %08lx)", nm, a, n, id_of(n), R(n + 0x78a), R(n + 0x792));
}
// --- player 2 gets his own fighters too (owner, 2026-12-19): C08A to C08E, as many as came out for player 1, never more than his charisma allows ---
static int sew_hidden(DWORD a) { return (R(R(a + 8) + 0x3c) & 0x400) != 0; }
static int sew_give(DWORD id) {
    static const char nFollow[] = "Friendly_Follow"; DWORD p1 = hud_of(1), p2 = hud_of(2), h = hero_of(2), data[2];
    if (in_list(p2, id)) return 1; if (!knows_actor(p2, id)) return 1;
    if ((int)R(p2 + 0x1fae) >= (int)R(p2 + 0x1fba)) { logf("sewer: player 2 has no room for %08lx", id); return 1; }
    if (in_list(p1, id)) ((TCX1)(0x00597E00u + g_delta))(p1, 0, id); data[0] = (DWORD)nFollow; data[1] = id_of(h);
    ((TC3)VF(h, 0x12c))(h, 0, id, R(p2 + 0x1d2d) & 0xffff, (DWORD)data); ((TCX1)(0x005967B0u + g_delta))(p2, 0, id);
    logf("sewer: %08lx follows player 2 (P1 %lu, P2 %lu)", id, R(p1 + 0x1fae), R(p2 + 0x1fae)); return 1;
}
static void scene_name(char *s);
static void sew_hole(float *out, const float *from) {                             // the sewer lid nearest to player 1 when the map starts (list at ffgame +0xc69, 9 bytes each, id at +4)
    DWORD ff = R(VA_G_FFGAME), n = R(ff + 0xc69), k, l; float m[9], q[3], me[3], best = 1e9f; if (from) memcpy(me, from, 12); else getpos(hero_of(1), m, me); memcpy(out, me, 12);
    for (k = 0; k < n && k < 40; k++) if ((l = obj_of(R(ff + 0xc6d + 9 * k + 4))) != 0) { getpos(l, m, q); if (apart(q, me) < best) { best = apart(q, me); out[0] = q[0] + 10; out[1] = q[1] - 150; out[2] = q[2] + 100;   /* the same spot under the lid as in the game's script */ if (g_ventest) logf("lid %08lx matrix %.2f %.2f %.2f / %.2f %.2f %.2f / %.2f %.2f %.2f", l, m[0], m[1], m[2], m[3], m[4], m[5], m[6], m[7], m[8]); } }
}
static struct { DWORD id; int done; float at[3]; } g_sewtrack;     // he waits hidden at .at and is then put where he comes out: a sewer lid, or the vent in C08A
static void sew_tick(void) {
    DWORD n = GetTickCount(), a; int i, k; float m[9], q[3]; char sc[96]; if (!g_sewon || !hero_of(2) || !hud_of(2) || !hud_of(1)) return;
    if (g_sewnew) { g_sewnew = 0; memset(&g_sew, 0, sizeof g_sew); memset(&g_sewtrack, 0, sizeof g_sewtrack); g_sewcopy = 0; scene_name(sc); if (!strstr(sc, "\\C08")) return; sew_find(); for (i = 0; i < g_nwait; i++) { g_sew.ids[i] = id_of(g_wait[i]); if (!sew_hidden(g_wait[i])) { g_sew.seen[i] = 1; g_sew.out++; g_sew.last = n; } } g_sew.total = g_nwait; g_sew.ready = 1; sew_hole(g_sew.pos, 0); logf("sewer: %d fighters in this map, %d came out before player 2 was there; the hole is at %.0f %.0f %.0f", g_nwait, g_sew.out, g_sew.pos[0], g_sew.pos[1], g_sew.pos[2]); }
    if (!g_sew.ready) return;
    if (g_sew.sim > 0 && (int)(n - g_sew.next) > 0) { for (i = g_sew.total - 1; i >= 0 && g_sew.seen[i]; i--) ; if (i >= 0 && (a = obj_of(g_sew.ids[i])) != 0) { getpos(hero_of(1), m, q); q[0] += 120; logf("sewer test: %d out at %.0f %.0f %.0f", i, q[0], q[1], q[2]); sew_call(a, 1, q); } g_sew.sim--; g_sew.next = n + 900; }
    for (i = 0; i < g_sew.total; i++) if (!g_sew.seen[i] && (a = obj_of(g_sew.ids[i])) != 0 && !sew_hidden(a)) {
        g_sew.seen[i] = 1; for (k = 0; k < g_sew.sent; k++) if (g_sew.mine[k].id == g_sew.ids[i]) break; if (k < g_sew.sent) continue;
        getpos(a, m, q); if (!g_sewtrack.id && !g_sew.out) { g_sewtrack.id = g_sew.ids[i]; memcpy(g_sewtrack.at, q, 12); } g_sew.out++; g_sew.last = n; g_sew.first = g_sew.ids[i]; g_sew.firstat = n; logf("sewer: fighter %d came out at %.0f %.0f %.0f (%d so far)", i, q[0], q[1], q[2], g_sew.out); }
    if (g_ventest && g_sew.first && (a = obj_of(g_sew.first)) != 0 && n - g_sew.firstat < 4000) { static DWORD told; if (n - told > 150) { told = n; getpos(a, m, q); logf("trace %08lx %lu ms: %.0f %.0f %.0f order %lu", g_sew.first, n - g_sew.firstat, q[0], q[1], q[2], R(a + 0x77f)); } }
    if (g_sewtrack.id && !g_sewtrack.done && (a = obj_of(g_sewtrack.id)) != 0) { getpos(a, m, q); if (apart(q, g_sewtrack.at) > 300.0f) { g_sewtrack.done = 1; memcpy(g_sew.pos, q, 12); logf("sewer: the first one appeared at %.0f %.0f %.0f, player 2's do too", q[0], q[1], q[2]); } }
    if (g_sew.out && !g_sew.want && n - g_sew.last > 4000) {
        k = (int)R(hud_of(2) + 0x1fba) - (int)R(hud_of(2) + 0x1fae); g_sew.want = g_sew.out < k ? g_sew.out : k; if (g_sew.want > 16) g_sew.want = 16; if (g_sew.want < 1) g_sew.want = -1;
        logf("sewer: %d came out for player 1, player 2 gets %d (room for %d)", g_sew.out, g_sew.want < 0 ? 0 : g_sew.want, k); }
    if (g_sew.sent < g_sew.want && (int)(n - g_sew.next) > 0 && !is_dead(hero_of(2))) {
        DWORD pick = 0; g_sew.next = n + 900;
        for (i = g_sew.total - 1; i >= 0 && !pick; i--) if (!g_sew.seen[i] && (a = obj_of(g_sew.ids[i])) != 0 && sew_hidden(a)) { g_sew.seen[i] = 1; pick = a; }
        if (!pick) { with_refs_unlocked(sew_copy); pick = g_sewmade; if (!pick) { g_sew.want = g_sew.sent; return; } g_sew.next = n + 900; }
        g_sew.mine[g_sew.sent].id = id_of(pick); g_sew.mine[g_sew.sent].at = n; g_sew.sent++; sew_call(pick, 2, g_sew.pos); logf("sewer: %08lx called for player 2 (%d of %d)", id_of(pick), g_sew.sent, g_sew.want);
    }
    for (k = 0; k < g_sew.sent; k++) if (!g_sew.mine[k].given && n - g_sew.mine[k].at > 1500) {
        if (!(a = obj_of(g_sew.mine[k].id)) || n - g_sew.mine[k].at > 20000) { g_sew.mine[k].given = 1; logf("sewer: %08lx never came out", g_sew.mine[k].id); continue; }
        if (!sew_hidden(a) && (R(a + 0x77f) == 3 || n - g_sew.mine[k].at > 4000) && R(a + 0x77f) != 5) g_sew.mine[k].given = sew_give(g_sew.mine[k].id); }
}
// tests: "fling <p> <vx> <vy> <vz>" gives a player a speed of his own; "roam <s> <x> <y> <z>" lets player 2 run around that place by himself and logs his top speed
static float g_top, g_topv; static DWORD g_hold; static int g_nx, g_roamall; static DWORD g_roamuntil; static float g_roam[3];
// --- zoom research (2026-12-23): camera numbers, item in hand and machine gun mode of each player; test commands "camdump <p>", "zoomlog 0|1" ---
static int g_zoomlog = 0;
static int mg_off(DWORD h) { int k; DWORD v; for (k = 0; k < 0xc00; k++) { if (!rdmem(h + k, &v, 4) || v < 0x10000) continue; if (R(v) == 0x006B7820u + g_delta) return k; } return -1; }
static void camdump(int p) { DWORD h = hero_of(p), c = h ? R(h + 0x84e) : 0, v; int k, n = 0, ok; float f; char line[800]; if (!c) { logf("camdump: no camera"); return; }
    for (k = 0; k < 0x200; k += 4) { if (k % 0x40 == 0) { if (n) logf("%s", line); n = sprintf_s(line, sizeof line, "cam%d %08lx +%03x:", p, c, k); } v = 0; rdmem(c + k, &v, 4); memcpy(&f, &v, 4); ok = (v & 0x7f800000) && f > -1e5f && f < 1e5f; n += ok ? sprintf_s(line + n, sizeof line - n, " %.3f", f) : sprintf_s(line + n, sizeof line - n, " %lx", v); }
    if (n) logf("%s", line); logf("cam%d machine gun mode at hero +%x", p, mg_off(h)); }
static void zoom_watch(int p, DWORD h) {
    static DWORD lc[3], lhand[3]; static int lmg[3], lmgnow[3]; static float lf[3]; DWORD c = R(h + 0x84e), hand; float f; int mg; const char *nm;
    if (!g_zoomlog || !c) return; f = RF(c + 0x5c); hand = ((TC0)VF(h, 0x504))(h, 0); { DWORD mv = R(h + 0x479); int k, n = 0; static int lu[3]; char ol[120]; ol[0] = 0; if (mv) for (k = 0; k < 0xc00; k++) if (k != 0x479 && R(h + k) == mv) n += sprintf_s(ol + n, sizeof ol - n, " +%x", k), k += 3; if ((n != 0) != lu[p]) { lu[p] = n != 0; logf("zoom: player %d machine gun movement %08lx also at:%s", p, mv, n ? ol : " none"); } } { static DWORD at[3]; DWORD t = GetTickCount(); if (t - at[p] > 300) { at[p] = t; lmgnow[p] = mg_off(h); } } mg = lmgnow[p];
    if (c != lc[p] || hand != lhand[p] || mg != lmg[p] || fabs(f - lf[p]) > 0.001f) { nm = hand ? item_name(hand) : 0; logf("zoom: player %d camera %08lx vt %08lx +5c %.3f hand '%s' machine gun %x", p, c, R(c) - g_delta, f, nm ? nm : "-", mg); lc[p] = c; lhand[p] = hand; lmg[p] = mg; lf[p] = f; }
}
static void tutact_cmd(int n);
static int g_spinrest = 1;                 // frame wait sleeps instead of spinning (see patch_spin)
// test only: "prof <s>" samples the main thread's code address every ms for s seconds and logs where the time goes (by module, and by 64-byte piece of code with the caller)
static DWORD WINAPI prof_thread(LPVOID a) {
    static DWORD ip[20000], ret[20000]; int n = 0, i, j, secs = (int)(INT_PTR)a; DWORD end = GetTickCount() + 1000u * secs; HANDLE t = OpenThread(THREAD_SUSPEND_RESUME | THREAD_GET_CONTEXT, FALSE, g_mainthread); CONTEXT c; DWORD f0 = R(R(VA_G_ENGINE) + 0x3c), t0 = GetTickCount();
    if (!t) return 0;
    while (GetTickCount() < end && n < 20000) { if (SuspendThread(t) != (DWORD)-1) { c.ContextFlags = CONTEXT_CONTROL; if (GetThreadContext(t, &c)) { ip[n] = c.Eip; ret[n] = 0; rd32(c.Ebp + 4, &ret[n]); n++; } ResumeThread(t); } Sleep(1); }
    CloseHandle(t); logf("prof: %d samples in %d s, %.1f frames a second", n, secs, (R(R(VA_G_ENGINE) + 0x3c) - f0) * 1000.0 / (GetTickCount() - t0));
    { struct { char m[40]; int k; } mods[24]; int nm = 0; for (i = 0; i < n; i++) { HMODULE h = 0; char p[MAX_PATH] = "?", *b; if (GetModuleHandleExA(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT, (LPCSTR)ip[i], &h)) GetModuleFileNameA(h, p, MAX_PATH); b = strrchr(p, '\\'); b = b ? b + 1 : p;
        for (j = 0; j < nm && strcmp(mods[j].m, b); j++) {} if (j == nm && nm < 24) { strncpy_s(mods[nm].m, sizeof mods[nm].m, b, _TRUNCATE); mods[nm].k = 0; nm++; } if (j < 24) mods[j].k++; }
      for (j = 0; j < nm; j++) logf("prof: module %s %d%%", mods[j].m, mods[j].k * 100 / (n ? n : 1)); }
    { static DWORD key[20000]; static int cnt[20000]; int nk = 0, best, b2; for (i = 0; i < n; i++) { DWORD k2 = ip[i] & ~0x3fu; for (j = 0; j < nk && key[j] != k2; j++) {} if (j == nk) { key[nk] = k2; cnt[nk] = 0; nk++; } cnt[j]++; }
      for (b2 = 0; b2 < 12; b2++) { best = -1; for (j = 0; j < nk; j++) if (cnt[j] > 0 && (best < 0 || cnt[j] > cnt[best])) best = j; if (best < 0) break;
          { DWORD r = 0; for (i = 0; i < n; i++) if ((ip[i] & ~0x3fu) == key[best]) { r = ret[i]; break; } logf("prof: %08lx (static %08lx) %d%%, a caller %08lx (static %08lx)", key[best], key[best] - g_delta, cnt[best] * 100 / n, r, r - g_delta); } cnt[best] = 0; } }
    return 0;
}
// test only: hardware write watch on a player's camera zoom (+0x5c), logs the code that writes it. "wbp <p>" on, "wbp 0" off
static DWORD g_wbpaddr; static DWORD g_wbpips[24]; static int g_nwbp, g_wbplen = 3;
static LONG CALLBACK wbp_veh(EXCEPTION_POINTERS *e) {
    DWORD ip; int i; if (e->ExceptionRecord->ExceptionCode != EXCEPTION_SINGLE_STEP || !(e->ContextRecord->Dr6 & 1)) return EXCEPTION_CONTINUE_SEARCH;
    ip = e->ContextRecord->Eip; for (i = 0; i < g_nwbp && g_wbpips[i] != ip; i++); if (i == g_nwbp && i < 24) { g_wbpips[g_nwbp++] = ip; logf("wbp: zoom written by code before static %08lx, now %.3f, esi %08lx ebp %08lx ret static %08lx caller-ret static %08lx", ip - g_delta, RF(g_wbpaddr), e->ContextRecord->Esi, e->ContextRecord->Ebp, R(e->ContextRecord->Ebp + 4) - g_delta, R(R(e->ContextRecord->Ebp) + 4) - g_delta); if (ip - g_delta == 0x006624aau) { float sp[8]; rdmem(e->ContextRecord->Esi, sp, 32); logf("wbp: spring %.3f %.3f %.3f %.3f %.3f %.3f %.3f %.3f", sp[0], sp[1], sp[2], sp[3], sp[4], sp[5], sp[6], sp[7]); } }
    e->ContextRecord->Dr6 = 0; return EXCEPTION_CONTINUE_EXECUTION;
}
static DWORD WINAPI wbp_thread(LPVOID a) {
    HANDLE t = OpenThread(THREAD_SUSPEND_RESUME | THREAD_GET_CONTEXT | THREAD_SET_CONTEXT, FALSE, g_mainthread); CONTEXT c; DWORD addr = (DWORD)a; if (!t) return 0;
    SuspendThread(t); memset(&c, 0, sizeof c); c.ContextFlags = CONTEXT_DEBUG_REGISTERS; if (GetThreadContext(t, &c)) { c.Dr0 = addr; c.Dr7 = addr ? (1u | (1u << 16) | ((DWORD)g_wbplen << 18)) : 0; c.Dr6 = 0; SetThreadContext(t, &c); }
    ResumeThread(t); CloseHandle(t); return 0;
}
static void wbp_cmd(int p) {
    static int added; DWORD h = p > 0 ? hero_of(p) : 0, c = h ? R(h + 0x84e) : 0; HANDLE th; if (!added) { AddVectoredExceptionHandler(1, wbp_veh); added = 1; }
    g_wbplen = 3; if (p < 0 && (h = hero_of(-p)) != 0) { c = 0; g_wbplen = 0; g_wbpaddr = h + 0x802; logf("wbp: health of player %d (its top byte)", -p); } else
    g_wbpaddr = c ? c + 0x5c : 0; g_nwbp = 0; th = CreateThread(NULL, 0, wbp_thread, (LPVOID)g_wbpaddr, 0, NULL); if (th) { WaitForSingleObject(th, 2000); CloseHandle(th); } logf("wbp: watching %08lx", g_wbpaddr);
}
static int runaway_cmd(const char *b) {
    int p = 0, s = 0; float v[3] = {0};
    if (!strncmp(b, "fling ", 6)) { if (sscanf_s(b + 6, "%d %f %f %f", &p, &v[0], &v[1], &v[2]) == 4 && (p == 1 || p == 2) && hero_of(p)) { memcpy((void *)(hero_of(p) + 0x445), v, 12); logf("test: player %d flung with %.0f %.0f %.0f", p, v[0], v[1], v[2]); } return 1; }
    if (!strncmp(b, "redpart ", 8)) { g_redpart = atoi(b + 8) / 100.0f; logf("red when hurt: %.0f%%", g_redpart * 100); return 1; }
    if (!strncmp(b, "redhit", 6)) { int k; typedef void(__fastcall *TCH)(DWORD, DWORD, float, DWORD, DWORD); for (k = 1; k < 3; k++) if (hero_of(k)) ((TCH)(0x0058B9C0u + g_delta))(hero_of(k), 0, -(float)atoi(b + 6), 0, 0); return 1; }      // with "god 1": only the picture
    if (!strncmp(b, "sewl", 4)) { sew_list(); return 1; }
    if (!strncmp(b, "tutact ", 7)) { tutact_cmd(atoi(b + 7)); return 1; }
    if (!strncmp(b, "blastdbg ", 9)) { g_blastdbg = atoi(b + 9); logf("blastdbg %d", g_blastdbg); return 1; }
    if (!strncmp(b, "spin ", 5)) { g_spinrest = atoi(b + 5); logf("cpu: frame wait sleeps %d", g_spinrest); return 1; }
    if (!strncmp(b, "prof ", 5)) { int sec = atoi(b + 5); if (sec < 1) sec = 5; CloseHandle(CreateThread(NULL, 0, prof_thread, (LPVOID)(INT_PTR)sec, 0, NULL)); logf("prof: %d s", sec); return 1; }
    if (!strncmp(b, "atobj ", 6)) { int p = 0; DWORD o = 0; float m9[9], q[3] = {0}; if (sscanf_s(b + 6, "%d %lx", &p, &o) == 2 && (p == 1 || p == 2) && hero_of(p) && o > 0x10000) { getpos(o, m9, q); logf("test: object %08lx at %.0f %.0f %.0f", o, q[0], q[1], q[2]); q[1] += 95; q[0] += 60; put_hero(p, q); } return 1; }
    if (!strncmp(b, "wbp ", 4)) { wbp_cmd(atoi(b + 4)); return 1; }
    if (!strncmp(b, "camdump ", 8)) { camdump(atoi(b + 8)); return 1; }
    if (!strncmp(b, "zoomlog ", 8)) { g_zoomlog = atoi(b + 8); return 1; }
    if (!strncmp(b, "wound ", 6)) { DWORD id = strtoul(b + 6, 0, 16), o = obj_of(id), db = DB(), m = ((TC4)VF(db, 0x114))(db, 0, (DWORD)"MSG_InstantDeath", 0, (DWORD)"coop", 4) & 0xffff; if (o) ((TC3)VF(o, 0x128))(o, 0, m, 0, 0); logf("test: %08lx hurt, order %lu", id, o ? R(o + 0x77f) : 0); return 1; }
    if (!strncmp(b, "healid ", 7)) { int p = atoi(b + 7); DWORD o = obj_of(strtoul(b + 9, 0, 16)); float m9[9], q[3]; if (o) logf("test: order %lu before", R(o + 0x77f)); if (o && hero_of(p)) { getpos(o, m9, q); q[0] += 80; q[1] += 95; put_hero(p, q); hHeal(hero_of(p), 0, o); logf("test: player %d healed %08lx, order %lu", p, id_of(o), R(o + 0x77f)); } return 1; }
    if (!strncmp(b, "bare", 4)) { DWORD g = hero_of(2) ? parent_of(hero_of(2)) : 0, o = g ? child_named(g, "MonkeyWrench") : 0, fl; if (o) { fl = R(R(o + 8) + 0x3c); *(DWORD *)(R(o + 8) + 0x3c) = (fl & ~0x400u) | 0x200000; } logf("test: copied wrench %08lx shown", o); return 1; }
    if (!strncmp(b, "hold ", 5)) { int p = atoi(b + 5), i, n; DWORD h = hero_of(p), ids[40]; const char *t; if (h) { n = item_ids(h, ids, 40); for (i = 0; i < n; i++) if ((t = item_name(obj_of(ids[i]))) != NULL && !_stricmp(t, b + 7)) { ((TCX1)VF(h, 0x480))(h, 0, ids[i]); logf("test: player %d holds %s", p, t); break; } } return 1; }
    if (!strncmp(b, "defs", 4)) { defs_cmd(); return 1; }
    if (!strncmp(b, "heal ", 5)) { int p = 0, n = 0; DWORD o; if (sscanf_s(b + 5, "%d %d", &p, &n) == 2 && (p == 1 || p == 2) && n >= 0 && n < g_ndefs && (o = obj_of(g_defs[n])) != 0 && hero_of(p)) { float m9[9], q[3]; getpos(o, m9, q); q[0] += 80; q[1] += 95; put_hero(p, q); logf("test: player %d heals %08lx", p, g_defs[n]); hHeal(hero_of(p), 0, o); } return 1; }
    if (!strncmp(b, "noname ", 7)) { g_noname = atoi(b + 7); logf("test: noname %d", g_noname); return 1; }
    if (!strncmp(b, "sews ", 5)) { int i = 0, q = 1; sscanf_s(b + 5, "%d %d", &i, &q); sew_send(i, q); return 1; }
    if (!strncmp(b, "sewe", 4)) { int i; sew_find(); for (i = 0; i < 2; i++) { events(i ? "original" : "copy", g_wait[i], 0); events(i ? "original group" : "copy group", parent_of(g_wait[i]), 0); } return 1; }
    if (!strncmp(b, "chari", 5)) { *(int *)(hud_of(1) + 0x1fba) = atoi(b + 5); return 1; }
    if (!strncmp(b, "lid", 3)) { DWORD o = obj_of(gget("LevelController")), ff = R(VA_G_FFGAME), db = DB(), n = R(ff + 0xc69), k, m = ((TC4)VF(db, 0x114))(db, 0, (DWORD)"Msg_SaveHeroPosMat", 0, (DWORD)"coop", 4) & 0xffff; DWORD gv[2] = {0}, gm = ((TC4)VF(db, 0x114))(db, 0, (DWORD)"GETMISSIONVAR", 0, (DWORD)"coop", 5) & 0xffff; int w = atoi(b + 3);
        gv[1] = (DWORD)"C08A_Vent"; if (o) ((TC3)VF(o, 0x128))(o, 0, gm, (DWORD)gv, 0); for (k = 0; k < n && k < 20; k++) { float m9[9], q[3] = {0}; DWORD l = obj_of(R(ff + 0xc6d + 9 * k + 4)); if (l) getpos(l, m9, q); logf("lid %lu: %08lx id %08lx at %.0f %.0f %.0f", k, l, R(ff + 0xc6d + 9 * k + 4), q[0], q[1], q[2]); }
        logf("lids %lu, start lid %08lx index %ld, C08A_Vent %lu", n, o ? R(o + 0x1050) : 0, o ? (long)R(o + 0x1048) : 0, gv[0]); if (w >= 0 && o && (DWORD)w < n) { ((TC3)VF(o, 0x128))(o, 0, m, R(ff + 0xc6d + 9 * w + 4), 0); logf("lid %d is the start now", w); } return 1; }
    if (!strncmp(b, "ventest", 7)) { g_ventest = atoi(b + 7); return 1; }
    if (!strncmp(b, "mvar ", 5)) { static char nv[32]; DWORD o = obj_of(gget("LevelController")), db = DB(), m = ((TC4)VF(db, 0x114))(db, 0, (DWORD)"SETMISSIONVAR", 0, (DWORD)"coop", 3) & 0xffff; strncpy_s(nv, sizeof nv, b + 5, _TRUNCATE); if (o) ((TC3)VF(o, 0x128))(o, 0, m, (DWORD)nv, 0); logf("mission var %s set on %08lx", nv, o); return 1; }
    if (!strncmp(b, "sewn", 4)) { g_sew.sim = atoi(b + 4); return 1; }
    if (!strncmp(b, "sewauto", 7)) { g_sewon = atoi(b + 7); return 1; }
    if (!strncmp(b, "sewc", 4)) { with_refs_unlocked(sew_copy); return 1; }
    if (!strncmp(b, "carry", 5)) { g_carrieron = atoi(b + 5); logf("carrier rule %d", g_carrieron); return 1; }
    if (!strncmp(b, "itf ", 4)) { show_itemflags(atoi(b + 4)); return 1; }
    if (!strncmp(b, "nx ", 3)) { g_nx = atoi(b + 3); return 1; }
    if (!strncmp(b, "roamall", 7)) { g_roamall = atoi(b + 7); logf("roam: every button %d", g_roamall); return 1; }
    if (!strncmp(b, "roam ", 5)) { if (sscanf_s(b + 5, "%d %f %f %f", &s, &v[0], &v[1], &v[2]) == 4 && hero_of(2)) { memcpy(g_roam, v, 12); v[1] += 95.0f; put_hero(2, v); g_roamuntil = (GetTickCount() + 1000 * s) | 1; g_top = g_topv = 0; logf("test: player 2 roams for %d s", s); } return 1; }
    return 0;
}
static void roam_tick(DWORD h) {                                  // a new random push of the sticks every 0.2 to 1 s
    static DWORD next, told, home; DWORD n = GetTickCount(); float m[9], c[3] = {0}, v[3]; if (!g_roamuntil) return;
    if ((int)(n - g_roamuntil) > 0) { g_roamuntil = 0; g_scriptuntil[2] = 0; logf("test: roam ends, top speed %.0f, own %.1f; pushes with the item in hand %lu, floor pieces switched off %lu times, guard acted %lu times", g_top, g_topv, g_hold, g_selfcarry, g_saved); g_hold = 0; return; }
    getpos(h, m, c); if (n - told > 5000) { told = n; logf("roam: at %.0f %.0f %.0f, top speed %.0f, own %.1f", c[0], c[1], c[2], g_top, g_topv); g_top = g_topv = 0; }
    if (n - home > 2000 && apart(c, g_roam) > 900.0f) { home = n; memcpy(v, g_roam, 12); v[1] += 95.0f; put_hero(2, v); g_runn[2] = 0; }
    if ((int)(n - next) < 0) return; next = n + 200 + rand() % 800;
    memset(&g_script[2], 0, sizeof g_script[2]); g_script[2].ly = (short)(rand() % 4 ? 32700 : -32700); g_script[2].lx = (short)((rand() % 3 - 1) * 32700); g_script[2].rx = (short)((rand() % 5 - 2) * 16000); if (rand() % 6 == 0) g_script[2].btn = 0x1000; if (g_roamall > 1) { const char *w = item_name(((TC0)VF(h, 0x504))(h, 0)); static const WORD y[] = {0, 0x1000, 0x2000, 0}; if (!w || strcmp(w, g_roamall == 2 ? "Binoculars" : "BombC4")) { memset(&g_script[2], 0, sizeof g_script[2]); g_script[2].btn = n / 300 % 2 ? 0x200 : 0; next = n + 150; } else { g_hold++; g_script[2].btn = y[rand() % 4]; } } else if (g_roamall) { static const WORD x[] = {0, 0, 0x200, 0x200, 0x2000, 0x1000, 0x40, 0x8000}; g_script[2].btn = x[rand() % 8]; g_script[2].rt = rand() % 2 ? 255 : 0; g_script[2].lt = rand() % 3 ? 0 : 255; } g_scriptuntil[2] = (n + 1500) | 1;
}
static int run_guard(int p, DWORD h) {
    static LARGE_INTEGER fq; LARGE_INTEGER q; RUNREC r, *l; int i, bad, k; float len, step; if (!fq.QuadPart) QueryPerformanceFrequency(&fq); QueryPerformanceCounter(&q);
    memset(&r, 0, sizeof r); getpos(h, r.m, r.c); r.t = (double)q.QuadPart / (double)fq.QuadPart; r.turn = RF(h + 0x80f); r.flags = R(h + 0x417); r.mv = R(h + 0x455); r.mvvt = r.mv ? R(r.mv) - g_delta : 0; rdmem(h + 0x445, r.v, 12); r.on = ((TC0)VF(h, 0x428))(h, 0); r.ride = *(BYTE *)(h + 0x591);
    if (g_runh[p] != h) { g_runh[p] = h; g_runn[p] = g_fast[p] = g_ngood[p] = 0; }
    if (g_runn[p] && r.t - g_run[p][(g_runn[p] - 1) & 63].t > 1.0) g_runn[p] = g_fast[p] = g_ngood[p] = 0;      // a level load, a pause or a fall in between: old places do not count
    l = g_runn[p] ? &g_run[p][(g_runn[p] - 1) & 63] : NULL; bad = !sane3(r.m, 9) || !sane3(r.c, 3);
    for (i = 0; i < 3 && !bad; i++) { len = r.m[i * 3] * r.m[i * 3] + r.m[i * 3 + 1] * r.m[i * 3 + 1] + r.m[i * 3 + 2] * r.m[i * 3 + 2]; if (!(len > 0.5f && len < 2.0f)) bad = 1; }
    step = l && !bad ? apart(r.c, l->c) : 0.0f; r.speed = l && r.t > l->t ? (float)(step / (r.t - l->t)) : 0.0f;
    g_fast[p] = step > 60.0f && r.speed > 6000.0f ? g_fast[p] + 1 : 0; g_run[p][g_runn[p]++ & 63] = r;
    if (p == 2) { float w = (float)sqrt(r.v[0] * r.v[0] + r.v[1] * r.v[1] + r.v[2] * r.v[2]); if (r.speed > g_top) g_top = r.speed; if (w > g_topv) g_topv = w; roam_tick(h); }
    { static float from[3]; static DWORD since[3]; DWORD n = GetTickCount(); int mate = 3 - p; float q[3];                  // behind a wall there is no floor: he fell for ever, alive, out of reach (C08E, 2026-12-19)
      if (!l || bad || r.c[1] > l->c[1] - 5.0f) { from[p] = r.c[1]; since[p] = n; }
      else if (from[p] - r.c[1] > 5000.0f && n - since[p] > 800 && hero_of(mate) && !is_dead(hero_of(mate)) && g_trail[mate].n) {
          memcpy(q, g_trail[mate].n == 2 ? g_trail[mate].old : g_trail[mate].now, 12); q[1] += 95.0f; logf("runaway: player %d fell %.0f below the map, goes to player %d", p, from[p] - r.c[1], mate);
          *(float *)(h + 0x445) = *(float *)(h + 0x449) = *(float *)(h + 0x44d) = 0.0f; put_hero(p, q); from[p] = q[1]; since[p] = n; g_runn[p] = g_fast[p] = g_ngood[p] = 0; g_trail[p].n = 0; return 1; } }
    if (!bad && g_fast[p] < 3) {
        if (!g_fast[p] && (!g_ngood[p] || r.t - g_good[p][1].t > 0.5)) { g_good[p][0] = g_ngood[p] ? g_good[p][1] : r; g_good[p][1] = r; g_ngood[p] = 1; } return 0;
    }
    if (g_saved++ < 12) {
        logf("runaway: player %d %s, last frames:", p, bad ? "has a broken place or heading" : "is far too fast");
        for (k = g_runn[p] > 64 ? g_runn[p] - 64 : 0; k < g_runn[p]; k++) { l = &g_run[p][k & 63]; logf("runaway:  t %.3f at %.0f %.0f %.0f speed %.0f own %.1f %.1f %.1f on %08lx ride %d turn %.3f flags %08lx move %08lx vt %08lx heading %.2f %.2f %.2f / %.2f %.2f %.2f / %.2f %.2f %.2f", l->t, l->c[0], l->c[1], l->c[2], l->speed, l->v[0], l->v[1], l->v[2], l->on, l->ride, l->turn, l->flags, l->mv, l->mvvt, l->m[0], l->m[1], l->m[2], l->m[3], l->m[4], l->m[5], l->m[6], l->m[7], l->m[8]); }
    }
    if (g_saved <= 12) { DWORD last = 0; int up; for (k = g_runn[p] > 64 ? g_runn[p] - 64 : 0; k < g_runn[p]; k++) { DWORD id = g_run[p][k & 63].on, o; if (!id || id == last) continue; last = id; for (o = obj_of(id), up = 0; o && up < 5; up++, o = parent_of(o)) describe(up ? "runaway:    inside" : "runaway: he stood on", o); } }
    g_fast[p] = 0; g_runn[p] = 0;
    *(float *)(h + 0x445) = *(float *)(h + 0x449) = *(float *)(h + 0x44d) = 0.0f; ((TC1)VF(h, 0x424))(h, 0, 0); *(BYTE *)(h + 0x591) = 0;      // his own speed and the thing that carries him: kept, every put-back made him three times faster (2026-12-19 21:55)
    if (!g_ngood[p]) return 0;
    { float m[9], c[3]; memcpy(m, g_good[p][0].m, sizeof m); memcpy(c, g_good[p][0].c, sizeof c); c[1] += 20.0f;
      { static DWORD first[3]; static int again[3]; DWORD n = GetTickCount(); int mate = 3 - p; if (n - first[p] > 4000) { first[p] = n; again[p] = 0; }     // the old place throws him out again: go to the other player
        if (++again[p] > 2 && hero_of(mate) && !is_dead(hero_of(mate)) && g_trail[mate].n == 2 && sane3(g_trail[mate].old, 3)) { memcpy(c, g_trail[mate].old, 12); c[1] += 95.0f; logf("runaway: the third time, player %d goes to player %d", p, mate); } }
      ((TC2)VF(h, 0x5f0))(h, 0, (DWORD)m, (DWORD)c); *(float *)(h + 0x80f) = 0.0f; g_trail[p].n = 0; if (g_saved <= 12) logf("runaway: player %d put back at %.0f %.0f %.0f", p, c[0], c[1], c[2]); }
    return 1;
}
// --- machine gun zoom (owner's option, 2026-12-23, "MACHINE GUN ZOOM" in SPLIT SCREEN OPTIONS): a player who zoomed with the thing in his hand (binoculars, sniper rifle) and then
// gets on a mounted machine gun keeps the strongest zoom he reached, fixed, until he gets off. Without zoom before, the gun's view stays normal.
// The camera's zoom is +0x5c (1.414 normal, 0.175 with the binoculars); hero +0x455 is the movement in use, +0x479 the machine gun one; the game eases +0x5c back to normal on the gun ---
static int g_mgzoom; static DWORD g_mgcam[3]; static float g_mgkeep[3];
// The camera's controller eases the zoom each frame with the engine's spring (0x00662330, called at 0x005cb961: spring +0x56b, value camera +0x5c, target +0x46d).
// For a player on the gun with a kept zoom, the target becomes the kept zoom.
typedef void(__fastcall *SPRING)(DWORD, DWORD, DWORD, float, float);
static void __fastcall hSpringZoom(DWORD spring, DWORD edx, DWORD val, float target, float speed) {
    int p; for (p = 1; p < 3; p++) if (val && g_mgcam[p] && val == g_mgcam[p] + 0x5c && g_mgkeep[p] > 0) target = g_mgkeep[p];
    ((SPRING)(0x00662330u + g_delta))(spring, edx, val, target, speed);
}
static void mg_zoom(int p, DWORD h) {
    static DWORD lasthand[3], handat[3]; static float best[3], keep[3]; static int ongun[3]; DWORD c = R(h + 0x84e), mv = R(h + 0x479), hand, n = GetTickCount(); float f; int on;
    if (!c) return; f = RF(c + 0x5c); on = mv && R(h + 0x455) == mv;
    if (!on) {
        if (ongun[p]) { ongun[p] = 0; if (keep[p] > 0) logf("machine gun zoom: player %d got off", p); keep[p] = 0; g_mgkeep[p] = 0; g_mgcam[p] = 0; }
        hand = ((TC0)VF(h, 0x504))(h, 0);
        if (hand && hand != lasthand[p]) { lasthand[p] = hand; best[p] = 0; }     // another thing taken in hand: nothing zoomed with it yet
        if (hand) { handat[p] = n; if (f > 0.01f && f < 1.3f && (best[p] == 0 || f < best[p])) best[p] = f; }
        return;
    }
    if (!ongun[p]) { ongun[p] = 1; keep[p] = g_mgzoom && best[p] > 0 && n - handat[p] < 3000 ? best[p] : 0; if (keep[p] > 0) logf("machine gun zoom: player %d keeps %.3f on the gun", p, keep[p]); }
    g_mgcam[p] = c; g_mgkeep[p] = keep[p];
}
static void unstick_tick(int p, DWORD h) {                        // every frame for a living player
    static DWORD held[3], inhole[3]; typedef SHORT(WINAPI *GAK)(int); static GAK gak; PADST st; float m[9], c[3] = {0}, to[3], d; DWORD n = GetTickCount(); int q = 3 - p, want;
    zoom_watch(p, h); mg_zoom(p, h); if (g_nx == p) { g_nx = 0; next_item(h); } hand_no_floor(p, h); if (run_guard(p, h)) return; getpos(h, m, c); d = g_trail[p].n ? apart(c, g_trail[p].now) : 0.0f;
    if (!g_trail[p].n || d > 1500.0f) { memcpy(g_trail[p].now, c, 12); g_trail[p].n = 1; } else if (d > 120.0f) { memcpy(g_trail[p].old, g_trail[p].now, 12); memcpy(g_trail[p].now, c, 12); g_trail[p].n = 2; }
    memset(&st, 0, sizeof st); if (!gak) gak = (GAK)GetProcAddress(GetModuleHandleW(L"user32.dll"), "GetAsyncKeyState");
    want = on_pad(p) ? pl_read(p, &st) && (st.btn & 0x80) : !deaf() && in_front() && gak && (gak(0x77) & 0x8000);
    if (!want) held[p] = 0; else if (!held[p]) held[p] = n | 1; else if (n - held[p] > 2000 && n - held[p] < 60000) {
        held[p] = n + 100000; if (!hero_of(q) || is_dead(hero_of(q)) || g_trail[q].n < 2) { logf("rescue: player %d asked, no place to go", p); return; }
        memcpy(to, g_trail[q].old, 12); to[1] += 95.0f; logf("rescue: player %d goes to player %d", p, q); put_hero(p, to); g_trail[p].n = 0; return;
    }
    if (c[1] < 60.0f && c[1] > -60.0f && fabs(c[0] - 750.0f) < 110.0f && fabs(c[2] + 1195.0f) < 110.0f && in_level("C01A")) {
        if (!inhole[p]) inhole[p] = n | 1; else if (n - inhole[p] > 3000) { inhole[p] = 0; to[0] = 713.0f; to[1] = 113.0f; to[2] = -1489.0f; logf("rescue: player %d out of the hole under the stairs", p); put_hero(p, to); }
    } else inhole[p] = 0;
}

// --- one owner per recruit ---
static int in_list(DWORD hud, DWORD id) { DWORD i, n = R(hud + 0x1fae); for (i = 0; i < n && i < 125; i++) if (R(hud + 0x1dae + 4 * i) == id) return 1; return 0; }
static DWORD hud_of(int p) { DWORD h = hero_of(p); return h ? R(h + 0x852) : 0; }
static DWORD __fastcall hOwned(DWORD hud, DWORD edx, DWORD id) {    // used by the search for someone to recruit
    DWORD a = hud_of(1), b = hud_of(2), other = hud == a ? b : a; int po = hud == a ? 2 : 1;
    if (a && b && a != b && (hud == a || hud == b) && !g_out[po] && in_list(other, id)) return 1;
    if (a && hud == b && a != b) { DWORD i, n = R(a + 0x4ef); for (i = 0; i < n && i < 128; i++) if (R(a + 0x2ef + 4 * i) == id) return 1; }   // the level only tells player 1's HUD who may not be recruited
    return ((TCX1)(0x00597A20u + g_delta))(hud, edx, id);
}
static int knows_actor(DWORD hud, DWORD id) {   // 0x005967b0 looks the actor up in this table and does not check the result
    DWORD a = R(hud + 0x1da2), e = R(hud + 0x1da6); for (; a && a < e && e - a < 8192; a += 4) if (R(R(a)) == id) return 1; return 0;
}
static struct { DWORD id, until; int to; } g_heal[8];
static void __fastcall hHeal(DWORD h, DWORD edx, DWORD actor) {
    DWORD id = id_of(actor); int p = h == hero_of(1) ? 1 : h == hero_of(2) ? 2 : 0, i; DWORD other = p ? hud_of(3 - p) : 0;
    ((TCX1)(0x00592410u + g_delta))(h, edx, actor);
    if (!other || no_recruit(h)) return;
    for (i = 0; i < g_nfreed; i++) if (g_freed[i].id == id) break;                  // the script of a wounded rebel reads this when he gets up
    if (i < g_nfreed) g_freed[i].p = p; else if (!in_list(other, id) && !in_list(hud_of(p), id) && g_nfreed < 64) { g_freed[g_nfreed].id = id; g_freed[g_nfreed++].p = p; logf("recruits: player %d healed %08lx, nobody's yet", p, id); }
    if (!in_list(other, id)) return;
    for (i = 0; i < 8; i++) if (!g_heal[i].id) { g_heal[i].id = id; g_heal[i].to = p; g_heal[i].until = GetTickCount() + 8000; logf("recruits: player %d healed %08lx of player %d", p, id, 3 - p); break; }
}
static void recruits_tick(void) {
    sew_tick(); {
    DWORD a = hud_of(1), b = hud_of(2), i, id, act, n = GetTickCount(); int k; static const char nFollow[] = "Friendly_Follow"; if (!a || !b || a == b) return;
    for (k = 0; k < 8; k++) {
        DWORD to, from, hero, data[2]; if (!g_heal[k].id) continue; id = g_heal[k].id; act = obj_of(id);
        if (!act || (int)(n - g_heal[k].until) > 0) { g_heal[k].id = 0; continue; }
        if (R(act + 0x77f) == 5) continue;                                          // still getting up
        hero = hero_of(g_heal[k].to); to = hud_of(g_heal[k].to); from = hud_of(3 - g_heal[k].to); g_heal[k].id = 0;
        if (!in_list(from, id) || in_list(to, id) || !knows_actor(to, id)) continue;
        ((TC0)(0x00597B50u + g_delta))(to, 0);                                      // full: lets a wounded one go, as the game does
        if ((int)R(to + 0x1fae) >= (int)R(to + 0x1fba)) { logf("recruits: player %d has no room, %08lx stays", g_heal[k].to, id); continue; }
        ((TCX1)(0x00597E00u + g_delta))(from, 0, id); data[0] = (DWORD)nFollow; data[1] = id_of(hero);
        ((TC3)VF(hero, 0x12c))(hero, 0, id, R(to + 0x1d2d) & 0xffff, (DWORD)data); ((TCX1)(0x005967B0u + g_delta))(to, 0, id);
        logf("recruits: %08lx now follows player %d (P1 %lu, P2 %lu)", id, g_heal[k].to, R(a + 0x1fae), R(b + 0x1fae));
    }
    for (i = 0; i < R(a + 0x1fae) && i < 125; i++) {                                 // never in both lists: the leader the actor knows keeps him
        id = R(a + 0x1dae + 4 * i); if (!in_list(b, id) || !(act = obj_of(id))) continue;
        k = R(act + 0x92e) == hero_of(2) ? 1 : 2; ((TCX1)(0x00597E00u + g_delta))(k == 1 ? a : b, 0, id); logf("recruits: %08lx was in both lists, taken from player %d", id, k); break;
    }
} }

// --- direct level change for tests: the same steps as the game's own level start (0x0059c620) ---
static void go_level(const char *a) {
    char code[8] = {0}, path[64], cur[96]; DWORD e = R(VA_G_ENGINE), db = DB(); int i; sscanf_s(a, "%7s", code, (unsigned)sizeof code); scene_name(cur);
    for (i = 0; code[i]; i++) if (!isalnum((unsigned char)code[i])) return;
    if (!strchr("CMR", code[0]) || strlen(code) < 4 || (_strnicmp(cur, "SCENES\\SinglePlayer\\C", 21) && _strnicmp(cur, "SCENES\\Cutscenes", 16))) { logf("go: bad level or not in the campaign (%s)", cur); return; }
    sprintf_s(path, sizeof path, code[0] == 'C' ? "Singleplayer\\%s\\Loader" : "Cutscenes\\MovieCuts\\FF_%s\\Loader", code); logf("go: %s -> %s", cur, path); g_step = "go level";
    ((TC4)VF(e, 0xc))(e, 0, 0, 0, 0, 0); ((TC0)VF(db, 0xa4))(db, 0); ((TCX1)VF(db, 0xa0))(db, 0, (DWORD)path); ((TCX1)VF(db, 0xb4))(db, 0, 0); g_step = "idle";
}
// --- safe house of C02A: the door shuts behind player 1 (0x005bacc0 switches the closed door on when he enters) and leaves player 2 outside: let it stay open ---
static TCM2 o_care02;
static DWORD __fastcall hCare02(DWORD self, DWORD edx, DWORD msg, DWORD arg) {
    if ((WORD)msg == (WORD)R(self + 0x4a) && hero_of(2)) { logf("C02A: the safe house door stays open for player 2"); return 0; }
    return o_care02(self, edx, msg, arg);
}
// --- roof gate of C01A: the script of Jones swaps the open gate for the closed one (two calls, 28 bytes): blank them when the script loads ---
typedef void(__fastcall *LDIMG)(DWORD, DWORD, DWORD, DWORD, DWORD);
static DWORD g_defs[32]; static int g_ndefs;
static DWORD g_defector;                   // the loaded script of the wounded rebels (C03C, C04C, C07A, C07B, C08A)
static DWORD g_prisoner;                   // the loaded script of the prisoners (C03C, C04C)
static DWORD g_snp[24], g_snpst[24]; static int g_nsnp;                        // running sniper scripts, for the test command "snipers"
static DWORD g_sniper;                     // the loaded script of the roof snipers (C02B)
static int image_skip(DWORD c, DWORD base, DWORD len, DWORD at, const BYTE *was, int n, DWORD to) {   // same script, same bytes there: put a jump (0x4d, target) over them
    DWORD p = R(c + 0x54), e = R(c + 0x58), q = p + at - base; if (R(c + 0x48) != base || !p || e - p != len || q + n > e || memcmp((void *)q, was, n)) return 0; *(BYTE *)q = 0x4d; *(DWORD *)(q + 1) = to; return 1;
}
static void __fastcall hLoadImage(DWORD c, DWORD edx, DWORD a, DWORD b, DWORD d) {
    static const BYTE gate[28] = {0x2f,0x80,0x03,0x96,0x0c,0x00,0x6e,0x01,0x22,0x00,0x00,0x01,0x00,0x00,0x2f,0x70,0x03,0x96,0x0c,0x00,0x65,0x01,0x23,0x00,0x00,0x01,0x00,0x00};
    static const BYTE hold[7] = {0x65,0x6c,0x05,0,0,0,0};          // BoxSniper: "v_56c = 0" when it starts to aim; see below
    static const BYTE led[3] = {0x2f,0x30,0x00}; DWORD p;         // Prisoner: "load v_30", the hero to follow
    ((LDIMG)(0x005FF2B0u + g_delta))(c, edx, a, b, d);
    if (image_skip(c, 0x387f, 0x16b3, 0x4381, gate, 28, 0x439d)) logf("C01A: the roof gate will stay open");
    if (R(c + 0x48) == 0xf625 && R(c + 0x58) - R(c + 0x54) == 0x804 && (p = R(c + 0x54) + 0xfdac - 0xf625) && !memcmp((void *)p, led, 3)) { g_prisoner = c; logf("prisoner script found"); }
    if (R(c + 0x48) == 0xf625 && R(c + 0x58) - R(c + 0x54) == 0x400 && (p = R(c + 0x54) + 0xf867 - 0xf625) && !memcmp((void *)p, led, 3)) { g_defector = c; logf("defector script found"); }
    if (image_skip(c, 0xd261, 0x30a, 0xd390, hold, 7, 0xd397)) {
        static const BYTE dep[12] = {0x2f,0x70,0x05,0x4f,0x57,0xd3,0,0,1,0,0,0};   // scripted runs only: the snipers die at once when the depot of C02A is gone (the test profile); leave them alive
        if (deaf() && image_skip(c, 0xd261, 0x30a, 0xd289, dep, 12, 0xd357)) logf("test: roof snipers stay alive");
        g_sniper = c; g_nsnp = 0; logf("C02B: roof sniper script found");
    }
}
static void patch_area(void);
// --- flag (owner, 2026-12-23): the US flag picture FF_C06A_Flag_01a (rebel bases, DXT1 256x128, 9 mips) and FF_Mfa_Flag_03a_0001 (the raised flag in missions,
// DXT3 256x128, 1 mip) get the flag chosen in the setup ("flag=co|ar|es|mx|pe" in coop_options.txt; none or "us" = the game's own). Each texture goes through
// 0x006130c0 (thiscall: source, out; calls at 0x00612f04, 0x0061309b) before it is made; the source gives its name (vt+4), format (vt+8), mip count (vt+34) and
// mip i (vt+38: size, w, h, -, pixels). The flag is drawn here from its plain colours and shaded with the brightness of the player's own texture (folds, dirt),
// then encoded DXT1 into the same memory. No picture or data of the game is in the mod ---
#define FW 256
#define FH 128
static char g_flagcode[4]; static int g_flaglog = 1;
static void c565(WORD v, int *c) { c[0] = ((v >> 11) & 31) * 255 / 31; c[1] = ((v >> 5) & 63) * 255 / 63; c[2] = (v & 31) * 255 / 31; }
static WORD to565(const int *c) { return (WORD)((((c[0] * 31 + 127) / 255) << 11) | (((c[1] * 63 + 127) / 255) << 5) | ((c[2] * 31 + 127) / 255)); }
static int in_disc(float u, float v, float cu, float cv, float r, float asp) { float a = (u - cu) * asp, b = v - cv; return a * a + b * b < r * r; }
static int flag_rgb(const char *k, float u, float v, int *c) {       // the flags' plain colours (from their official specifications, rounded); 0 = unknown code
    static const int T[][3] = {{252, 209, 22}, {0, 56, 147}, {206, 17, 38}, {116, 172, 223}, {255, 255, 255}, {246, 180, 14}, {170, 21, 27}, {241, 191, 0}, {0, 104, 71}, {120, 80, 40}, {60, 130, 60}, {217, 16, 35}, {220, 30, 30}, {30, 60, 220}, {30, 180, 40}, {240, 220, 30}};
    int i = -1;
    if (!strcmp(k, "co")) i = v < 0.5f ? 0 : v < 0.75f ? 1 : 2;
    else if (!strcmp(k, "ar")) i = v > 1 / 3.0f && v < 2 / 3.0f ? (in_disc(u, v, 0.5f, 0.5f, 0.09f, 1.6f) ? 5 : 4) : 3;
    else if (!strcmp(k, "es")) i = v < 0.25f || v >= 0.75f ? 6 : 7;
    else if (!strcmp(k, "mx")) i = u < 1 / 3.0f ? 8 : u >= 2 / 3.0f ? 2 : in_disc(u, v, 0.5f, 0.5f, 0.13f, 1.75f) ? (in_disc(u, v, 0.5f, 0.47f, 0.07f, 1.75f) ? 9 : 10) : 4;
    else if (!strcmp(k, "pe")) i = u < 1 / 3.0f || u >= 2 / 3.0f ? 11 : 4;
    else if (!strcmp(k, "tt")) i = u < 0.5f ? (v < 0.5f ? 12 : 13) : (v < 0.5f ? 14 : 15);   // test pattern: which way the picture lies
    if (i < 0) return 0; c[0] = T[i][0]; c[1] = T[i][1]; c[2] = T[i][2]; return 1;
}
static void dxt1_block(const BYTE *px, int w, int h, int bx, int by, BYTE *o) {   // 4-colour DXT1, end points = darkest and brightest pixel of the block
    int P[16][3], k, j, lo = 0, hi = 0, a, z, C[4][3], best, bd, d, q; DWORD ix = 0; WORD wa, wz;
    for (k = 0; k < 16; k++) { int x = bx * 4 + (k & 3), y = by * 4 + (k >> 2); const BYTE *p; if (x >= w) x = w - 1; if (y >= h) y = h - 1; p = px + 4 * (y * w + x); P[k][0] = p[0]; P[k][1] = p[1]; P[k][2] = p[2]; }
#define LUM(c) ((c)[0] * 30 + (c)[1] * 59 + (c)[2] * 11)
    for (k = 1; k < 16; k++) { if (LUM(P[k]) < LUM(P[lo])) lo = k; if (LUM(P[k]) > LUM(P[hi])) hi = k; }
    wa = to565(P[hi]); wz = to565(P[lo]); if (wa < wz) { WORD t = wa; wa = wz; wz = t; }
    *(WORD *)o = wa; *(WORD *)(o + 2) = wz; if (wa == wz) { *(DWORD *)(o + 4) = 0; return; }
    c565(wa, C[0]); c565(wz, C[1]); for (j = 0; j < 3; j++) { C[2][j] = (2 * C[0][j] + C[1][j]) / 3; C[3][j] = (C[0][j] + 2 * C[1][j]) / 3; }
    for (k = 0; k < 16; k++) { best = 0; bd = 0x7fffffff; for (q = 0; q < 4; q++) { d = 0; for (j = 0; j < 3; j++) { a = C[q][j] - P[k][j]; d += a * a; } if (d < bd) { bd = d; best = q; } } ix |= (DWORD)best << (2 * k); }
    *(DWORD *)(o + 4) = ix; (void)z;
#undef LUM
}
// the game's picture (DXT1, or the colour halves of DXT3 when step is 16) -> brightness, blurred, as a factor 0.55 .. 1.15 around its mean
static void flag_shade(const BYTE *src, int step, float *sh) {
    static float lum[FW * FH]; int bx, by, k, x, y, dx, dy, n; float mean = 0, s;
    for (by = 0; by < FH / 4; by++) for (bx = 0; bx < FW / 4; bx++) { const BYTE *b = src + step * (by * (FW / 4) + bx) + (step == 16 ? 8 : 0); int C[4][3], j; WORD v0 = *(WORD *)b, v1 = *(WORD *)(b + 2); DWORD ix = *(DWORD *)(b + 4);
        c565(v0, C[0]); c565(v1, C[1]); for (j = 0; j < 3; j++) if (v0 > v1 || step == 16) { C[2][j] = (2 * C[0][j] + C[1][j]) / 3; C[3][j] = (C[0][j] + 2 * C[1][j]) / 3; } else { C[2][j] = (C[0][j] + C[1][j]) / 2; C[3][j] = 0; }
        for (k = 0; k < 16; k++) { int *c = C[(ix >> (2 * k)) & 3]; lum[(by * 4 + (k >> 2)) * FW + bx * 4 + (k & 3)] = 0.3f * c[0] + 0.59f * c[1] + 0.11f * c[2]; } }
    for (y = 0; y < FH; y++) for (x = 0; x < FW; x++) { s = 0; n = 0; for (dy = -10; dy <= 10; dy += 2) for (dx = -10; dx <= 10; dx += 2) { int xx = x + dx, yy = y + dy; xx = xx < 0 ? 0 : xx >= FW ? FW - 1 : xx; yy = yy < 0 ? 0 : yy >= FH ? FH - 1 : yy; s += lum[yy * FW + xx]; n++; } sh[y * FW + x] = s / n; mean += s / n; }
    mean /= FW * FH; if (mean < 1) mean = 1; for (k = 0; k < FW * FH; k++) { s = sh[k] / mean; sh[k] = s < 0.55f ? 0.55f : s > 1.15f ? 1.15f : s; }
}
static int flag_draw(const char *code, const float *sh, BYTE *px) {    // RGBA FW x FH
    int x, y, j, c[3]; for (y = 0; y < FH; y++) for (x = 0; x < FW; x++) { BYTE *p = px + 4 * (y * FW + x); if (!flag_rgb(code, (x + 0.5f) / FW, (y + 0.5f) / FH, c)) return 0;
        for (j = 0; j < 3; j++) { int v = (int)(c[j] * (code[0] == 't' ? 1.0f : sh[y * FW + x]) + 0.5f); p[j] = (BYTE)(v > 255 ? 255 : v); } p[3] = 255; } return 1;
}
static void flag_half(BYTE *px, int *w, int *h) {    // next mip, in place
    int nw = *w > 1 ? *w / 2 : 1, nh = *h > 1 ? *h / 2 : 1, x, y, j, dx, dy; for (y = 0; y < nh; y++) for (x = 0; x < nw; x++) for (j = 0; j < 4; j++) { int s = 0; for (dy = 0; dy < 2; dy++) for (dx = 0; dx < 2; dx++) { int xx = 2 * x + dx, yy = 2 * y + dy; if (xx >= *w) xx = *w - 1; if (yy >= *h) yy = *h - 1; s += px[4 * (yy * *w + xx) + j]; } px[4 * (y * nw + x) + j] = (BYTE)((s + 2) / 4); }
    *w = nw; *h = nh;
}
typedef void(__fastcall *TEXREAD)(DWORD, DWORD, DWORD, DWORD);
static void __fastcall hTexRead(DWORD self, DWORD edx, DWORD src, DWORD out) {
    static float sh[FW * FH]; static BYTE px[FW * FH * 4]; const char *nm = (const char *)((TC0)VF(src, 4))(src, 0); char n[40] = ""; int i, nm_ok; DWORD fmt;
    nm_ok = nm && rdmem((DWORD)nm, n, 39); n[39] = 0; fmt = nm_ok ? ((TC0)VF(src, 8))(src, 0) : 0;
    if (nm_ok && g_flaglog && strstr(n, "Flag")) logf("flag: texture '%s' format %08lx, %lu mips", n, fmt, ((TC0)VF(src, 0x34))(src, 0));
    if (nm_ok && g_flagcode[0] && !strcmp(n, "FF_C06A_Flag_01a") && fmt == 0x44585431) {
        DWORD nmip = ((TC0)VF(src, 0x34))(src, 0), done = 0, *m0 = (DWORD *)((TCX1)VF(src, 0x38))(src, 0, 0); int w = FW, h = FH;
        if (m0 && m0[1] == FW && m0[2] == FH && m0[0] == FW * FH / 2 && m0[4]) {
            flag_shade((BYTE *)m0[4], 8, sh);
            if (flag_draw(g_flagcode, sh, px)) for (i = 0; i < 9 && (DWORD)i < nmip; i++) { DWORD *m = (DWORD *)((TCX1)VF(src, 0x38))(src, 0, (DWORD)i), bw = w > 3 ? w / 4 : 1, bh = h > 3 ? h / 4 : 1, bx, by;
                if (m && (int)m[1] == w && (int)m[2] == h && m[0] == bw * bh * 8 && m[4]) { for (by = 0; by < bh; by++) for (bx = 0; bx < bw; bx++) dxt1_block(px, w, h, bx, by, (BYTE *)m[4] + 8 * (by * bw + bx)); done++; }
                flag_half(px, &w, &h); }
        }
        logf("flag: '%s' drawn on %s (%lu of %lu mips)", g_flagcode, n, done, nmip);
    }
    if (nm_ok && g_flagcode[0] && !strcmp(n, "FF_Mfa_Flag_03a_0001") && fmt == 0x44585433) {     // DXT3, 1 mip: only the colour half of each 16-byte block, the game's alpha stays
        DWORD *m = (DWORD *)((TCX1)VF(src, 0x38))(src, 0, 0), bx, by; int ok = m && m[1] == FW && m[2] == FH && m[0] == FW * FH && m[4];
        if (ok) { flag_shade((BYTE *)m[4], 16, sh); ok = flag_draw(g_flagcode, sh, px); }
        if (ok) for (by = 0; by < FH / 4; by++) for (bx = 0; bx < FW / 4; bx++) dxt1_block(px, FW, FH, bx, by, (BYTE *)m[4] + 16 * (by * (FW / 4) + bx) + 8);
        logf("flag: '%s' %s on %s", g_flagcode, ok ? "drawn" : "NOT drawn (other size or code)", n);
    }
    ((TEXREAD)(0x006130C0u + g_delta))(self, edx, src, out);
}
static void flag_cmd(const char *a) { while (*a == ' ') a++; strncpy_s(g_flagcode, sizeof g_flagcode, a, 2); if (!strcmp(g_flagcode, "us")) g_flagcode[0] = 0; logf("flag: '%s' from the next level on", g_flagcode); }
// --- CPU (owner, 2026-12-23): the game's frame wait (end of 0x00421d20, sysinterfacewintel.cpp) spins on the timer until 0.016 s have passed since the frame began.
// In a window Present already waits, in full screen it does not, so one core runs at 100 %. The loop's int64-to-double call at 0x00421e70 (ticks since the frame began in
// ecx:edx, ticks per second as float at [edi+58h]) now first sleeps 1 ms while more than 2.5 ms are left. "spin 0" = the game's own spinning (test) ---
static DWORD g_cvt; static double g_framemin;
static void __stdcall spin_rest(DWORD lo, DWORD hi, DWORD sys) {
    float fr; double el; static int tp; if (!g_spinrest || !rdmem(sys + 0x58, &fr, 4) || fr <= 0) return;
    if (!tp) { HMODULE m = LoadLibraryW(L"winmm.dll"); typedef UINT(WINAPI *TBP)(UINT); TBP f = m ? (TBP)GetProcAddress(m, "timeBeginPeriod") : NULL; tp = f && f(1) == 0 ? 1 : -1; logf("cpu: timer period 1 ms %s", tp > 0 ? "set" : "NOT set"); }
    el = (double)(__int64)(((unsigned __int64)hi << 32) | lo) / fr; if (g_framemin - el > (tp > 0 ? 0.0025 : 0.017)) Sleep(1);
}
__declspec(naked) static void hSpinRest(void) { __asm { push eax
    push ecx
    push edx
    push edi
    push edx
    push ecx
    call spin_rest
    pop edx
    pop ecx
    pop eax
    jmp dword ptr [g_cvt] } }
static void patch_spin(void) { g_cvt = 0x00633C60u + g_delta; rdmem(0x006785F0u + g_delta, &g_framemin, 8); logf("cpu: frame wait sleeps (%d), frame %.3f s", patch_call(0x00421E70u, 0x00633C60u, hSpinRest, "frame wait"), g_framemin); }
static void patch_early(void) { patch_spin(); patch_movie(); patch_area(); patch_call(0x005CB961u, 0x00662330u, hSpringZoom, "machine gun zoom spring"); logf("flag: texture hook %d", patch_call(0x00612F04u, 0x006130C0u, hTexRead, "texture 1") + patch_call(0x0061309Bu, 0x006130C0u, hTexRead, "texture 2")); logf("script loader: patch %d", patch_call(0x005FCA79u, 0x005FF2B0u, hLoadImage, "script loader")); }   // before any level loads

// --- cars and trucks push and crush ONE hero, the one found under "HitmanGround" when they were made (car +0x164a): do the same for player 2 ---
typedef void(__fastcall *CARPUSH)(DWORD, DWORD, DWORD, DWORD, DWORD, DWORD);
static int g_caron = 1;                    // test command "car 0|1"
static void cars_seen(DWORD car) {
    int i; DWORD n = GetTickCount(); float m[9], q[3] = {0}, dt; for (i = 0; i < g_ncars; i++) if (g_cars[i].car == car) break; if (i == g_ncars) { if (i >= 16) return; g_ncars++; memset(&g_cars[i], 0, sizeof g_cars[i]); g_cars[i].car = car; }
    if (n - g_cars[i].t < 200) return; getpos(car, m, q); dt = (float)(n - g_cars[i].t) / 1000.0f; if (g_cars[i].t && dt < 2.0f) { int k; for (k = 0; k < 3; k++) g_cars[i].v[k] = (q[k] - g_cars[i].p[k]) / dt; } memcpy(g_cars[i].p, q, 12); g_cars[i].t = n;
}
static void cars_cmd(void) { int i; for (i = 0; i < g_ncars; i++) logf("car %08lx at %.0f %.0f %.0f speed %.0f %.0f %.0f, %lu ms ago", g_cars[i].car, g_cars[i].p[0], g_cars[i].p[1], g_cars[i].p[2], g_cars[i].v[0], g_cars[i].v[1], g_cars[i].v[2], GetTickCount() - g_cars[i].t); logf("%d cars", g_ncars); }
static void car_meet(float ahead) {                              // "meet <units>": player 2 in front of the fastest car
    int i, b = -1; float v, best = 50.0f, q[3]; for (i = 0; i < g_ncars; i++) { v = (float)sqrt(g_cars[i].v[0] * g_cars[i].v[0] + g_cars[i].v[2] * g_cars[i].v[2]); if (GetTickCount() - g_cars[i].t < 1000 && v > best) { best = v; b = i; } }
    if (b < 0) { logf("meet: no car is moving"); return; } q[0] = g_cars[b].p[0] + g_cars[b].v[0] / best * ahead; q[1] = g_cars[b].p[1] + 95.0f; q[2] = g_cars[b].p[2] + g_cars[b].v[2] / best * ahead; logf("meet: car %08lx speed %.0f", g_cars[b].car, best); put_hero(2, q);
}
static void __fastcall hCarPush(DWORD car, DWORD edx, DWORD a, DWORD b, DWORD c, DWORD d) {
    CARPUSH f = (CARPUSH)(0x005172E0u + g_delta); DWORD h1 = hero_of(1), h2 = hero_of(2); f(car, edx, a, b, c, d); if (deaf()) cars_seen(car);
    if (!h1 || !h2 || R(car + 0x164a) != h1 || is_dead(h2)) return;
    { static DWORD last; DWORD n = GetTickCount(); float m[9], q[3] = {0}, o[3] = {0}; getpos(car, m, q); getpos(h2, m, o); if (apart(q, o) < 600.0f && n - last > 300) { last = n; logf("car %08lx is %.0f from player 2 (hp %.0f)%s", car, apart(q, o), RF(h2 + 0x7ff), g_caron ? "" : ", push off"); } }
    if (!g_caron) return; *(DWORD *)(car + 0x164a) = h2; f(car, edx, a, b, c, d); *(DWORD *)(car + 0x164a) = h1;
}

// --- sound: one listener, player 1's camera. A sound nearer to player 2's camera is put at the same place around player 1's, after the game placed it (it does so every frame) ---
static TC2 o_sndpos; static DWORD g_smoved[512]; static int g_nsm; static DWORD g_smtotal; static int g_sndon = 1;
// Diagnosis (owner, 2026-12-19: shots near player 2 are not heard): every kind of sound once, 3 frames after it starts, while the players are far apart
static struct { DWORD id, name, n; } g_sl[160]; static int g_nsl;
static void snd_note(DWORD self, DWORD id, DWORD s, float d1, float d2, int moved) {
    int i; DWORD nm = R(s + 0x7c), p = 0; char b[44] = {0}; for (i = 0; i < g_nsl; i++) if (g_sl[i].name == nm) break;
    if (i == g_nsl) { if (i >= 160) return; g_nsl++; g_sl[i].name = nm; g_sl[i].id = id; g_sl[i].n = 0; }
    if (g_sl[i].id != id || ++g_sl[i].n != 3) return; if (nm) p = ((TC1)VF(self, 0x78))(self, 0, nm); if (p) rdmem(p, b, 40);
    logf("sound '%s' type %lu state %lu flags %lx: %.0f from player 1's camera, %.0f from player 2's, moved %d, reach %.0f/%.0f, volume %.2f, delay %.2f", b, R(s + 8), R(s + 4), R(s + 0x40), d1, d2, moved, RF(s + 0x54), RF(s + 0x5c), RF(s + 0x58), RF(s + 0x78));
}
// trace (command "sndtrace 1"): follow every placed sound within 2500 of player 2 until it ends and say how many frames it waited (state 5, 2) and played (1)
static struct { DWORD id, nm, fr, st[16], prio; float d1, d2, vol; int moved; } g_tr[48]; static int g_trace; static DWORD g_trf;
static void snd_trace(DWORD id, DWORD s, float d1, float d2, int moved) {
    int i, k = -1; DWORD st = R(s + 4); for (i = 0; i < 48; i++) { if (g_tr[i].id == id) break; if (!g_tr[i].id && k < 0) k = i; }
    if (i == 48) { if (k < 0) return; i = k; memset(&g_tr[i], 0, sizeof g_tr[i]); g_tr[i].id = id; g_tr[i].nm = R(s + 0x7c); g_tr[i].d1 = d1; g_tr[i].d2 = d2; g_tr[i].moved = moved; }
    g_tr[i].fr = g_trf; if (st < 16) g_tr[i].st[st]++; g_tr[i].prio = R(s + 0xd0); g_tr[i].vol = RF(s + 0x58);
}
static void snd_trace_end(DWORD self) {
    int i; for (i = 0; i < 48; i++) if (g_tr[i].id && g_tr[i].fr != g_trf) { char b[44] = {0}; DWORD p = g_tr[i].nm ? ((TC1)VF(self, 0x78))(self, 0, g_tr[i].nm) : 0; if (p) rdmem(p, b, 40);
        logf("trace '%s' %s: frames waiting %lu, ready %lu, playing %lu, ended %lu; far %.0f / %.0f, moved %d, priority %lu, volume %.2f", b, g_tr[i].st[1] ? "PLAYED" : "NEVER PLAYED", g_tr[i].st[2], g_tr[i].st[5], g_tr[i].st[1], g_tr[i].st[3] + g_tr[i].st[8], g_tr[i].d1, g_tr[i].d2, g_tr[i].moved, g_tr[i].prio, g_tr[i].vol); g_tr[i].id = 0; }
    g_trf++;
}
static DWORD __fastcall hSndPos(DWORD self, DWORD edx, DWORD list, DWORD out) {
    DWORD r = o_sndpos(self, edx, list, out), h1 = hero_of(1), h2 = hero_of(2), f1, f2, it[4] = {0}, id, s, t; float m1[9], m2[9], a[3], b[3], v[3], w[3], d1, d2, k; int i, j, n = 0; g_nsm = 0;
    if (!g_sndon || !list || !h1 || !h2 || !R(h2 + 0x852) || !(f1 = R(h1 + 0x84e)) || !(f2 = R(h2 + 0x84e)) || f1 == f2) return r;
    if (!rdmem(R(f1 + 8), m1, 36) || !rdmem(R(f2 + 8), m2, 36) || !rdmem(R(f2 + 8) + 0x24, b, 12) || !rdmem(self + 0x6e, a, 12)) return r;
    if ((a[0]-b[0])*(a[0]-b[0]) + (a[1]-b[1])*(a[1]-b[1]) + (a[2]-b[2])*(a[2]-b[2]) < 200.0f * 200.0f) return r;      // side by side: nothing to do
    ((TC1)VF(list, 0x4c))(list, 0, (DWORD)it); id = ((TC1)VF(list, 0x5c))(list, 0, (DWORD)it);
    for (; it[0] && n < 2000; n++, id = ((TC1)VF(list, 0x5c))(list, 0, (DWORD)it)) {
        s = ((TC1)VF(DB(), 0x60))(DB(), 0, id); if (!s) continue; if ((t = R(s + 8)) == 4 || t == 5 || t == 8 || !rdmem(s + 0xd4, v, 12)) { snd_note(self, id, s, -1.0f, -1.0f, 0); continue; }
        for (d1 = d2 = 0, i = 0; i < 3; i++) { d1 += (v[i] - a[i]) * (v[i] - a[i]); d2 += (v[i] - b[i]) * (v[i] - b[i]); } if (g_trace && d2 < 2500.0f * 2500.0f) snd_trace(id, s, (float)sqrt(d1), (float)sqrt(d2), d2 < d1); if (d2 < 3000.0f * 3000.0f) snd_note(self, id, s, (float)sqrt(d1), (float)sqrt(d2), d2 < d1); if (!(d2 < d1)) continue;
        for (i = 0; i < 3; i++) w[i] = a[i];
        for (j = 0; j < 3; j++) { for (k = 0, i = 0; i < 3; i++) k += (v[i] - b[i]) * m2[3 * j + i]; for (i = 0; i < 3; i++) w[i] += k * m1[3 * j + i]; }
        for (i = 0; i < 3; i++) *(float *)(s + 0xd4 + 4 * i) = w[i]; if (g_nsm < 512) g_smoved[g_nsm++] = s; g_smtotal++;
    }
    if (g_trace) snd_trace_end(self);
    return r;
}
// ZSoundGraph (0x0053b8d0): a sound with flag 4 is dropped without a word when no chain of rooms joins it to the listener's room (shots, hits, falls; voices have no flag 4).
// Sounds moved to player 2's side were placed by us, so they skip that test: flag 4 off and 0x20 on ("no graph") for the length of the call
static TC3 o_graph; static int g_graphon = 1;
static DWORD __fastcall hGraph(DWORD self, DWORD edx, DWORD room, DWORD in, DWORD out) {
    static BYTE keep[512]; int i, n = g_graphon ? g_nsm : 0; DWORD r;
    for (i = 0; i < n; i++) { DWORD *fl = (DWORD *)(g_smoved[i] + 0x40); keep[i] = (BYTE)(*fl & 0x24); *fl = (*fl & ~4u) | 0x20; }
    r = o_graph(self, edx, room, in, out);
    for (i = n - 1; i >= 0; i--) { DWORD *fl = (DWORD *)(g_smoved[i] + 0x40); *fl = (*fl & ~0x24u) | keep[i]; }
    return r;
}
static void patch_graph(void) {
    void **slot = (void **)(0x006A2B78u + g_delta); if (R((DWORD)slot) == 0x0053B8D0u + g_delta) { swap_ptr(slot, hGraph, (void **)&o_graph); logf("sound: player 2's sounds skip the room graph"); } else logf("sound graph: unexpected slot");
}
static DWORD __fastcall hSndRoom(DWORD self, DWORD edx, DWORD snd, DWORD room) {   // "can it be heard from the listener's room": a moved sound can
    int i; for (i = 0; i < g_nsm; i++) if (g_smoved[i] == snd) return 1; return ((TC2)(0x005359F0u + g_delta))(self, edx, snd, room);
}

// --- roof snipers of C02B (BoxSniper.sdl): their script keeps one hero (+0x30), aims at +0x2a0 and shoots while +0x56c is set. Point it at whoever they can see ---
#define SNIPER_STATE 0xd38bu
static void saw(DWORD actor, DWORD heroid, int visible) {      // from the actors' own ObjectVisible / ObjectNotVisible messages
    DWORD id = id_of(actor); int p = heroid == id_of(hero_of(1)) ? 1 : hero_of(2) && heroid == id_of(hero_of(2)) ? 2 : 0, i; if (!p || !id) return;
    for (i = 0; i < g_nsees; i++) if (g_sees[i].id == id) break; if (i == g_nsees) { if (i >= 200) return; g_nsees++; memset(&g_sees[i], 0, sizeof g_sees[i]); g_sees[i].id = id; }
    g_sees[i].sees[p] = (BYTE)visible;
}
// --- prisoners: the gate tells them to follow when somebody opens it (0x005c2940); their script follows its one hero (+0x30): make that whoever opened ---
static void __fastcall hGateOpen(DWORD gate, DWORD edx, DWORD on) {
    DWORD geo = obj_of(R(gate + 0x50)), l = gate + 0x1ae, it[4] = {0}, id, h; float m[9], q[3] = {0}, a[3], d, best = 1e12f; int p, by = 1, n = 0;
    if (geo) getpos(geo, m, q); for (p = 1; p <= 2; p++) if ((h = hero_of(p)) != 0 && !is_dead(h)) { getpos(h, m, a); d = (a[0]-q[0])*(a[0]-q[0]) + (a[1]-q[1])*(a[1]-q[1]) + (a[2]-q[2])*(a[2]-q[2]); if (d < best) { best = d; by = p; } }
    if (on & 0xff) { ((TC1)VF(l, 0x4c))(l, 0, (DWORD)it); id = ((TC1)VF(l, 0x5c))(l, 0, (DWORD)it); for (; it[0] && n < 64; n++, id = ((TC1)VF(l, 0x5c))(l, 0, (DWORD)it)) if (g_nfreed < 64) { g_freed[g_nfreed].id = id; g_freed[g_nfreed++].p = by; } }
    logf("gate %08lx opened by player %d (%.0f away), %d prisoners told to follow", gate, by, sqrt(best), n); ((TCX1)(0x005C2940u + g_delta))(gate, edx, on);
}

static struct { DWORD c, n; } g_runs[128]; static int g_nruns;   // scripts that ran since the last "scripts" command
static void defs_cmd(void) {
    int i; for (i = 0; i < g_ndefs; i++) { DWORD o = obj_of(g_defs[i]); float m[9], q[3] = {0}; if (!o) { logf("defector %d %08lx gone", i, g_defs[i]); continue; } getpos(o, m, q); logf("defector %d %08lx at %.0f %.0f %.0f hp %.0f order %lu in P1 %d, P2 %d, leader P%d", i, g_defs[i], q[0], q[1], q[2], RF(o + 0x7ff), R(o + 0x77f), in_list(hud_of(1), g_defs[i]), hud_of(2) ? in_list(hud_of(2), g_defs[i]) : 0, R(o + 0x92e) == hero_of(1) ? 1 : R(o + 0x92e) && R(o + 0x92e) == hero_of(2) ? 2 : 0); }
    logf("%d defectors, script %08lx", g_ndefs, g_defector);
}
static void scripts_cmd(void) {
    int i; for (i = 0; i < g_nruns; i++) logf("script object %08lx base %lx length %lx ran %lu times%s%s", g_runs[i].c, R(g_runs[i].c + 0x48), R(g_runs[i].c + 0x58) - R(g_runs[i].c + 0x54), g_runs[i].n, g_runs[i].c == g_sniper ? " SNIPER" : "", g_runs[i].c == g_prisoner ? " PRISONER" : "");
    logf("%d scripts; sniper object %08lx, prisoner object %08lx", g_nruns, g_sniper, g_prisoner); g_nruns = 0;
}
static void snipers_cmd(void) {
    int i, k; for (i = 0; i < g_nsnp; i++) { DWORD pr = g_snp[i], d, me, o; float m[9], q[3] = {0}; if (R(pr + 0x96) != g_sniper) continue; d = R(pr + 0x9e); me = R(d + 0x1c); o = obj_of(me); if (o) getpos(o, m, q); for (k = 0; k < g_nsees; k++) if (g_sees[k].id == me) break;
        logf("sniper %08lx at %.0f %.0f %.0f state %lx flags %lx aims at %08lx seen %lu sees p1 %d p2 %d (heroes %08lx %08lx)", me, q[0], q[1], q[2], R(pr + 0x64), R(pr + 0xac), R(d + 0x2a0), R(d + 0x56c), k < g_nsees ? g_sees[k].sees[1] : -1, k < g_nsees ? g_sees[k].sees[2] : -1, id_of(hero_of(1)), hero_of(2) ? id_of(hero_of(2)) : 0); }
    logf("%d snipers", g_nsnp);
}
// --- Isabella (C02B) and Troy (C02A): their scripts wait until ONE hero (+0x30, player 1) is within 300, then set the mission flag and free them (charisma). Only player 1 could do it
// (owner, 2026-12-20). While they wait: the nearest living player. Afterwards they lead whoever came, and the other one only if that one is dead ---
static void guide_pick(DWORD proc) {
    DWORD c = R(proc + 0x96), len, d, o, h, want = 0, cur; float m[9], q[3] = {0}, a[3], best = 1e12f, v; int p, wait; if (!c || R(c + 0x48) != 0x387f) return;
    len = R(c + 0x58) - R(c + 0x54); if (!(len == 0x282 && in_level("C02B")) && !(len == 0x2f5 && in_level("C02A"))) return;
    d = R(proc + 0x9e); o = d ? obj_of(R(d + 0x1c)) : 0; if (!o || !hero_of(1) || !hero_of(2)) return; cur = R(d + 0x30); wait = R(proc + 0x64) == (len == 0x282 ? 0x390bu : 0x3920u);
    if (cur != id_of(hero_of(1)) && cur != id_of(hero_of(2))) return; if (!wait && !is_dead(obj_of(cur))) return;
    getpos(o, m, q); for (p = 1; p < 3; p++) { h = hero_of(p); if (is_dead(h) || g_out[p]) continue; getpos(h, m, a); v = apart(a, q); if (v < best) { best = v; want = id_of(h); } }
    if (want && want != cur) { *(DWORD *)(d + 0x30) = want; logf("guide: %s at %.0f %.0f %.0f %s player %d (%.0f away)", len == 0x282 ? "Isabella" : "Troy", q[0], q[1], q[2], wait ? "waits for" : "now leads", want == id_of(hero_of(2)) ? 2 : 1, best); }
}
static void __fastcall hVmRun(DWORD proc, DWORD edx) {         // scripts in turn, called by the game's own scheduler (0x00550f30; the default one at 0x005fd6f0 is not used)
    DWORD d, me, cur, ids[3]; int i, p; guide_pick(proc);
    if (deaf()) { d = R(proc + 0x96); for (i = 0; i < g_nruns && g_runs[i].c != d; i++); if (i < 128) { if (i == g_nruns) { g_runs[i].c = d; g_runs[i].n = 0; g_nruns++; } g_runs[i].n++; } }
    if (deaf() && g_defector && R(proc + 0x96) == g_defector) { me = R(R(proc + 0x9e) + 0x1c); for (i = 0; i < g_ndefs && g_defs[i] != me; i++); if (i == g_ndefs && i < 32) g_defs[g_ndefs++] = me; }
    if (g_sniper && R(proc + 0x96) == g_sniper) { for (i = 0; i < g_nsnp; i++) if (g_snp[i] == proc) break; if (i == g_nsnp && i < 24) { g_snpst[g_nsnp] = 0; g_snp[g_nsnp++] = proc; }
        if (i < 24 && g_snpst[i] != R(proc + 0x64)) { g_snpst[i] = R(proc + 0x64); logf("sniper %08lx state %lx, depot gone %lu", R(R(proc + 0x9e) + 0x1c), g_snpst[i], R(R(proc + 0x9e) + 0x570)); } }
    if (g_sniper && R(proc + 0x96) == g_sniper && R(proc + 0x64) == SNIPER_STATE && !(R(proc + 0xac) & 0x8800) && hero_of(1) && hero_of(2) && in_level("C02B")) {
        d = R(proc + 0x9e); me = R(d + 0x1c); cur = R(d + 0x2a0); ids[1] = id_of(hero_of(1)); ids[2] = id_of(hero_of(2)); p = cur == ids[2] ? 2 : cur == ids[1] ? 1 : 0;
        for (i = 0; i < g_nsees; i++) if (g_sees[i].id == me) break;
        if (p && i < g_nsees && !(g_sees[i].sees[p] && !is_dead(hero_of(p))) && g_sees[i].sees[3 - p] && !is_dead(hero_of(3 - p))) {
            *(DWORD *)(d + 0x30) = ids[3 - p]; *(DWORD *)(d + 0x56c) = 1; logf("sniper %08lx now aims at player %d", me, 3 - p);
            ((TC2)(0x005F9130u + g_delta))(proc, 0, SNIPER_STATE, 1);                          // aim again; then what the event code does after a state change (0x005f4ac0)
            *(WORD *)(proc + 0xac) = (WORD)((*(WORD *)(proc + 0xac) & 0xfff1) | 1); *(DWORD *)(proc + 0xa) = 0; *(DWORD *)(proc + 0x16) = 0;
        }
    }
    if (g_nfreed && hero_of(2) && (cur = R(proc + 0x96)) != 0 && (cur == g_prisoner || R(cur + 0x48) == 0xf625 || (R(cur + 0x48) == 0x568f && R(cur + 0x58) - R(cur + 0x54) == 0x9f96))) {     // friendly.sdl and the scripts made from it: +0x30 is the hero they report to
        d = R(proc + 0x9e); me = R(d + 0x1c); for (i = 0; i < g_nfreed; i++) if (g_freed[i].id == me) {
            DWORD want = id_of(hero_of(g_freed[i].p)); int joined = cur != g_prisoner && in_list(hud_of(g_freed[i].p), me); if (joined) want = id_of(hero_of(1));    // he is in: as with everybody else player 2 leads
            if (R(d + 0x30) != want && (R(d + 0x30) == id_of(hero_of(1)) || R(d + 0x30) == id_of(hero_of(2)))) { *(DWORD *)(d + 0x30) = want; if (!joined) logf("%s %08lx follows player %d", cur == g_prisoner ? "prisoner" : "recruits: healed", me, g_freed[i].p); }
            if (joined) g_freed[i] = g_freed[--g_nfreed]; break;
        }
    }
    ((TC0)(0x005F56F0u + g_delta))(proc, edx);
}
// --- music: a hero who dies sends Msg_Music_HeroDead (0x00593ea3); the music script then plays the "lost" tune, sets its +0x6c for good and repeats its last tune until the level ends ---
static DWORD __fastcall hMusicDead(DWORD h, DWORD edx, DWORD to, DWORD msg, DWORD z) {
    DWORD o = h == hero_of(1) ? hero_of(2) : hero_of(1); if (o && o != h && !is_dead(o)) { logf("music: one player down, the other goes on: no lost tune"); return 0; }
    return ((TC3)VF(h, 0x12c))(h, edx, to, msg, z);
}
static int patch_musicdead(void) {          // "call [edi+12ch]" (6 bytes) -> call + nop
    BYTE *p = (BYTE *)(0x00593EA3u + g_delta); static const BYTE was[6] = {0xff,0x97,0x2c,0x01,0,0}; DWORD o; if (memcmp(p, was, 6)) { logf("music: unexpected bytes"); return 0; }
    if (!VirtualProtect(p, 6, PAGE_EXECUTE_READWRITE, &o)) return 0; p[0] = 0xE8; *(int *)(p + 1) = (int)((DWORD)hMusicDead - (DWORD)(p + 5)); p[5] = 0x90; VirtualProtect(p, 6, o, &o); FlushInstructionCache(GetCurrentProcess(), p, 6); return 1;
}
// --- C04C crash (09:42:42): a particle packet whose transform pointer (packet +14h -> +20h) held other data. Skip such a packet, log it, and log when the engine recycles render pieces early ---
typedef void(__fastcall *PACKET)(DWORD, DWORD, DWORD, DWORD);
typedef void(__fastcall *RECYCLE)(DWORD, DWORD, DWORD, DWORD);
static PACKET o_packet; static DWORD g_drawbase, g_badpk, g_rec[3], g_recmax;
static DWORD ring_count(DWORD b) { DWORD w = R(b + 0x268), r = R(b + 0x26c); return w < r ? 0x2000 - ((r - w) >> 2) : (w - r) >> 2; }
static void __fastcall hPacket(DWORD ecx, DWORD edx, DWORD pk, DWORD dev) {
    DWORD p[6], q[9], m[4], t[0x3e], x = 0; const char *bad = NULL;
    if (!rdmem(pk, p, sizeof p)) bad = "packet"; else if (!rdmem(p[5], q, sizeof q)) bad = "+14"; else if (!rdmem(p[2], m, sizeof m)) bad = "+8";
    else if (!rdmem(q[8], t, sizeof t)) bad = "transform"; else if (!rdmem(q[2] + 0x1c, &x, 4)) bad = "list";
    if (!bad) { o_packet(ecx, edx, pk, dev); return; }
    if (g_badpk++ < 12) logf("render: bad packet %08lx (%s) skipped: %08lx %08lx %08lx %08lx %08lx %08lx, frame %lu, recycle ring %lu, early recycles %lu/%lu/%lu", pk, bad, p[0], p[1], p[2], p[3], p[4], p[5],
        R(R(VA_G_ENGINE) + 0x3c), g_drawbase ? ring_count(g_drawbase) : 0, g_rec[0], g_rec[1], g_rec[2]);
}
static void recycle(DWORD b, DWORD edx, DWORD keep, DWORD frame, int from) {
    DWORD n = ring_count(b); g_drawbase = b; g_rec[from]++;
    if (n > g_recmax + 256) { g_recmax = n; logf("render: recycle %d with %lu pieces waiting, up to frame %lu (now %lu)", from, n, frame, R(R(VA_G_ENGINE) + 0x3c)); }
    ((RECYCLE)(0x0063CC50u + g_delta))(b, edx, keep, frame);
}
static void __fastcall hRec0(DWORD b, DWORD edx, DWORD k, DWORD f) { recycle(b, edx, k, f, 0); }
static void __fastcall hRec1(DWORD b, DWORD edx, DWORD k, DWORD f) { recycle(b, edx, k, f, 1); }
static void __fastcall hRec2(DWORD b, DWORD edx, DWORD k, DWORD f) { recycle(b, edx, k, f, 2); }
// --- C04D crash (2026-12-23 15:42): a view's sorted draw list held a piece whose +14h block was reused memory (camera +20h = 0); 0x0065c050 read 0+0xc.
// Before a view draws its list (0x0065c3e0, called at 0x00615c16), take out the entries whose piece, block or camera cannot be read. Keys ending in 9 are stop marks (0x0065c42b), not pieces: kept ---
typedef char(__fastcall *VIEWDRAW)(DWORD, DWORD, DWORD);
static DWORD g_badent;
static int ent_ok(DWORD pc) { DWORD q, c, k; if (!rd32(pc + 0x14, &q) || !rd32(q + 0x20, &c) || !c || !rd32(c + 0xc, &k) || !rd32(k + 0xc, &k) || !rd32(k + 0x6c, &k)) return 0; return 1; }
static char __fastcall hViewDraw(DWORD v, DWORD edx, DWORD a) {
    DWORD n, *cur, *end, *w, *e;
    if (rd32(v + 0x20, &n) && n < 0x100000 && rd32(v + 0x24, (DWORD *)&cur)) {
        end = (DWORD *)(v + 0x28 + 8 * n);
        for (e = w = cur; e < end; e += 2) { if ((e[0] & 0xf) == 9 || ent_ok(e[1])) { if (w != e) { w[0] = e[0]; w[1] = e[1]; } w += 2; } else if (g_badent++ < 12) logf("render: draw entry %08lx (piece %08lx) taken out, frame %lu", e[0], e[1], R(R(VA_G_ENGINE) + 0x3c)); }
        if (w != end) *(DWORD *)(v + 0x20) = n - (DWORD)(end - w) / 2;
    }
    return ((VIEWDRAW)(0x0065C3E0u + g_delta))(v, edx, a);
}
static void patch_render(void) {
    void **slot = (void **)(0x006BDDB8u + g_delta); int n = 0;
    if (R((DWORD)slot) == 0x00618670u + g_delta) { swap_ptr(slot, hPacket, (void **)&o_packet); n++; }
    n += patch_call(0x00615C16u, 0x0065C3E0u, hViewDraw, "view draw list"); n += patch_call(0x0063EF81u, 0x0063CC50u, hRec0, "recycle 0"); n += patch_call(0x0064B646u, 0x0063CC50u, hRec1, "recycle 1"); n += patch_call(0x0064B801u, 0x0063CC50u, hRec2, "recycle 2");
    logf("render guard: %d of 5 patches on", n);
}
// --- far soldiers sleep (T pose, no reactions): CEntityTracker (0x005bfe00) measures from ONE follow camera, player 1's (awake: enemies up to 8000, others up to 5000).
// Entry = 0x17 bytes: actor, position, +10h awake, +11h last time it was needed (sleeps 4 s later). Keep the ones near player 2's camera needed, and wake them ---
static TC0 o_track; static int g_trackon = 1; static DWORD g_woken, g_kept;
// C08E, 2026-12-19 21:36 and 21:41: the game's pointer to its character tracker (ffgame +0x2c11) was 0 while the tracker was there, and the fires of the level (0x00583b80) stopped the game.
// Who clears it is not known. The pointer is put back from the tracker's own tick; until then the fires wait.
static DWORD g_tracker, g_trfix, g_trwait; static TC0 o_fire;
static int tracker_ok(DWORD t) { return t && R(t) == 0x006B38B4u + g_delta && R(t + 0x44); }
static int tracker_link(const char *who) {
    DWORD ff = R(VA_G_FFGAME); if (!ff) return 0; if (R(ff + 0x2c11)) return 1; if (!tracker_ok(g_tracker)) return 0;
    *(DWORD *)(ff + 0x2c11) = g_tracker; if (g_trfix++ < 20) { char b[96]; scene_name(b); logf("tracker: the pointer was 0, put back to %08lx by %s, player 2 %s, %s", g_tracker, who, hero_of(2) ? "there" : "not there yet", b); } return 1;
}
static void __fastcall hFire(DWORD o, DWORD edx) { if (!tracker_link("the fires")) { if (g_trwait++ < 20) logf("tracker: not known yet, the fires wait"); return; } o_fire(o, edx); }
static void __fastcall hTrack(DWORD t, DWORD edx) {
    static DWORD told; DWORD h, f, n, a, i, w = 0, k = 0, ent, tm, e; float c[3], m[9], q[3], now, lim; g_tracker = t; tracker_link("the tracker"); h = hero_of(2); n = R(t + 0x54); a = R(t + 0x50);
    if (g_trackon && h && n && n < 1024 && (R(t + 0x68) & 0xff) && (f = R(h + 0x84e)) && rdmem(R(f + 8) + 0x24, c, 12)) {
        now = (float)(int)R(R(VA_G_ENGINE) + 0x40) * 0.0009765625f;
        for (i = 0; i < n; i++) {
            e = a + i * 0x17; ent = R(e); if (!ent || !(tm = R(ent + 0x54))) continue; lim = R(tm + 4) == 2 ? 8000.0f : 5000.0f;
            q[0] = q[1] = q[2] = 0; getpos(ent, m, q); if (apart(q, c) >= lim) continue;
            if (*(BYTE *)(e + 0x10)) { *(float *)(e + 0x11) = now; k++; continue; }
            if (w >= 2) continue; w++; *(float *)(e + 0x11) = now; *(BYTE *)(e + 0x10) = 1;      // same steps as the game's own wake-up
            ((TC2)VF(ent, 0x110))(ent, 0, 0x10, 0); ((TC3)VF(R(t + 0x44), 0x130))(R(t + 0x44), 0, ent, R(t + 0x4a) & 0xffff, 0); ((TC1)VF(ent, 0x694))(ent, 0, 1);
        }
        g_woken += w; g_kept = k; if (w && GetTickCount() - told > 5000) { told = GetTickCount(); logf("soldiers: %lu woken near player 2 so far, %lu of %lu near him now", g_woken, k + w, n); }
    }
    o_track(t, edx);
}
// --- grenades, molotovs and fire look for their victims in the tracker's list (vtable +0x84: position, radius, cursor, team mask -> next actor, 0 at the end). It is filled once
// when the level loads, before player 2 exists, so no blast ever reached him, whoever threw it (owner, 2026-12-19). Hand him over after the last one, only to Explode.cpp ---
#define BLAST_END 0x7ffffffeu
static TC4 o_near; static int g_blaston = 1; static DWORD g_blasts;
static DWORD __fastcall hNear(DWORD t, DWORD edx, DWORD pos, DWORD radius, DWORD cursor, DWORD mask) {
    DWORD from = (DWORD)_ReturnAddress() - g_delta, r, h, tm, o, n, i; float m[9], q[3] = {0}, rad;
    if (*(DWORD *)cursor == BLAST_END) { *(DWORD *)cursor = 0xffffffff; return 0; }
    r = o_near(t, edx, pos, radius, cursor, mask);
    if (g_blastdbg > 0 && from >= 0x00582000u && from < 0x00586000u) { DWORD h1 = hero_of(1); g_blastdbg--; memcpy(&rad, &radius, 4); if (h1) getpos(h1, m, q); logf("blastdbg: from %08lx at %.0f %.0f %.0f radius %.0f mask %lx -> %08lx%s, P1 %.0f away", from, ((float *)pos)[0], ((float *)pos)[1], ((float *)pos)[2], rad, mask, r, r == h1 ? " (P1)" : "", h1 ? apart(q, (const float *)pos) : -1.0f); }
    if (r || !g_blaston || from < 0x00582000u || from >= 0x00586000u) return r;
    h = hero_of(2); if (!h || is_dead(h) || !(tm = R(h + 0x54)) || !(mask & (1u << (R(tm + 4) & 31)))) return 0;
    for (n = R(t + 0x54), i = 0; i < n && i < 1024; i++) if (R(R(t + 0x50) + i * 0x17) == h) return 0;      // already listed
    o = ((TC0)VF(h, 0x20))(h, 0); if (!o || (R(R(o + 8) + 0x3c) >> 10 & 1)) return 0;                        // the game skips these too
    memcpy(&rad, &radius, 4); getpos(h, m, q); if (apart(q, (const float *)pos) >= rad + 500.0f) return 0;   // same slack as the game; the caller measures again
    if (from >= 0x00583400u && from < 0x00583a00u && g_blasts++ < 40) logf("blast: player 2 is %.0f away, radius %.0f", apart(q, (const float *)pos), rad);
    *(DWORD *)cursor = BLAST_END; return h;
}
// --- the red picture over a hurt player (OSD +0x689, strength 0 to 1 at +0x68d, fades by itself): the owner wants it weaker. Only what is drawn changes ---
typedef void(__fastcall *TCALPHA)(DWORD, DWORD, float, DWORD);
static void __fastcall hRed(DWORD pic, DWORD edx, float a, DWORD i) { ((TCALPHA)(0x005EC2B0u + g_delta))(pic, edx, a * g_redpart, i); }
static void patch_red(void) { static int done; if (done) return; done = 1; logf("red when hurt: patch %d of 2, %.0f%%", patch_call(0x005A5C32u, 0x005EC2B0u, hRed, "red 1") + patch_call(0x005A5FE4u, 0x005EC2B0u, hRed, "red 2"), g_redpart * 100); }
static void patch_near(void) {
    patch_red(); if (R(0x006B83F8u + g_delta) == 0x005F1610u + g_delta) swap_ptr((void **)(0x006B83F8u + g_delta), hLoadScript, (void **)&g_loadscript); else logf("sewer: unexpected script loader");
    void **fire = (void **)(0x006AB604u + g_delta); if (R((DWORD)fire) == 0x00583B80u + g_delta) { swap_ptr(fire, hFire, (void **)&o_fire); logf("tracker: the fires are guarded"); } else logf("tracker: unexpected slot");
    void **slot = (void **)(0x006B3938u + g_delta); if (R((DWORD)slot) == 0x005C0330u + g_delta) { swap_ptr(slot, hNear, (void **)&o_near); logf("blast: grenades and fire reach player 2"); } else logf("blast: unexpected slot");
}
// --- C01A tutorial (owner, 2026-12-23): ZFFCareTaker_C01A (vtable 0x006b2864, tick 0x005b9f20 at slot +3c) sends "SelectedItem" only when PLAYER 1 holds
// the item: act 5 medkit (type 0x10, to +50 = Jones, flag +61), act 9 molotov (type 0x0c, to +4c = Bagzton, flag +60). If player 2 picked it up, the lesson waited for good.
// After the game's own tick, send the same message when player 2 holds that item. Item type of a hero: 0x00591b20 (ecx = hero) ---
static TC0 o_caretick; static DWORD g_ct;
// test only: "tutact <n>" = the caretaker gets "Completed tutorial Act n-1" (message id +72), the same message Jones and Bagzton send when a lesson is done
static void tutact_cmd(int n) { typedef void(__fastcall *TMSG)(DWORD, DWORD, short, int); if (!g_ct || R(g_ct) != 0x006B2864u + g_delta) { logf("tutact: no caretaker"); return; } ((TMSG)(0x005B9D50u + g_delta))(g_ct, 0, *(short *)(g_ct + 0x72), n - 1); logf("tutact: act now %lu", R(g_ct + 0x5c)); }
static void tut_item(DWORD ct, DWORD h2, int act, DWORD flag, DWORD to, DWORD type, const char *what) {
    DWORD t; if (R(ct + 0x5c) != (DWORD)act || *(BYTE *)(ct + flag) || !R(ct + to) || !R(ct + 0x44)) return;
    t = ((TC0)(0x00591B20u + g_delta))(h2, 0); if (t != type) return;
    *(BYTE *)(ct + flag) = 1; logf("tutorial: player 2 holds the %s, the lesson goes on", what);
    ((TC3)VF(R(ct + 0x44), 0x130))(R(ct + 0x44), 0, R(ct + to), *(WORD *)(ct + 0x76), 0);
}
static DWORD __fastcall hCareTick(DWORD ct, DWORD edx) {
    DWORD r = o_caretick(ct, edx), h2 = hero_of(2); g_ct = ct;
    { static DWORD la = 99; DWORD h1 = hero_of(1); if (R(ct + 0x5c) != la) { la = R(ct + 0x5c); logf("tutorial: act %lu (P1 holds type %lu, P2 holds type %lu)", la, h1 ? ((TC0)(0x00591B20u + g_delta))(h1, 0) : 99, h2 ? ((TC0)(0x00591B20u + g_delta))(h2, 0) : 99); } }
    if (h2 && !is_dead(h2) && R(ct) == 0x006B2864u + g_delta) { tut_item(ct, h2, 5, 0x61, 0x50, 0x10, "medkit"); tut_item(ct, h2, 9, 0x60, 0x4c, 0x0c, "molotov"); }
    return r;
}
static void patch_tutorial(void) { void **slot = (void **)(0x006B2864u + 0x3c + g_delta); if (R((DWORD)slot) == 0x005B9F20u + g_delta) { swap_ptr(slot, hCareTick, (void **)&o_caretick); logf("tutorial: player 2's items count"); } else logf("tutorial: unexpected slot"); }
// --- C01A: when the stairs blow up, the tutorial (ZFFCareTaker_C01A, 0x005b9ea1) takes a part of player 1's health (0x0058b9c0, health x [0x006b29f8]) for the medkit lesson.
// Player 2 was never hurt (write watch on his health, 2026-12-23). Owner: the blast hurts player 2 too, the same part of his own health ---
typedef float(__fastcall *THURT)(DWORD, DWORD, float, DWORD, DWORD);
static float __fastcall hStairsHurt(DWORD h, DWORD edx, float amt, DWORD a, DWORD b) {
    THURT orig = (THURT)(0x0058B9C0u + g_delta); DWORD h2 = hero_of(2); float b1 = RF(h + 0x7ff), r = orig(h, edx, amt, a, b), was;
    // the same part of his health as player 1 lost: the game doubles the hit for player 1 only (test: 1500 -> 300, player 2 with the same call 1500 -> 900)
    if (h == hero_of(1) && h2 && h2 != h && !is_dead(h2) && !g_out[2] && b1 > 0) { was = RF(h2 + 0x7ff); orig(h2, 0, was * (RF(h + 0x7ff) / b1 - 1.0f), a, b); logf("C01A: the stairs blast hurts player 2 too, health %.0f -> %.0f", was, RF(h2 + 0x7ff)); }
    return r;
}
static void patch_track(void) {
    void **slot = (void **)(0x006B38F0u + g_delta); if (R((DWORD)slot) == 0x005BFE00u + g_delta) { swap_ptr(slot, hTrack, (void **)&o_track); logf("soldiers: awake near both players"); } else logf("soldiers: unexpected slot"); patch_near();
}
// --- areas that notice who walks in (CCheckInside: level exits such as the boat of C05A, alarms, briefings) watch ONE object, hero 1 unless told otherwise.
// Player 2 counts too: "somebody is inside" = player 1 or player 2. C02A keeps its own rule (hCare02) ---
static TC0 o_inside; static int g_areaon = 1; static DWORD g_popen[3], g_mapin[3];      // g_mapin: last time player 2 stood at the rebel base's map
static int in_area(DWORD t, DWORD h) {                          // the same test as 0x004af500
    float v[4] = {0}; DWORD g = R(t + 0x44); if (!g || !rdmem(R(h + 8) + 0x30, v, 12)) return 0; ((TC1)VF(h, 0x84))(h, 0, (DWORD)v); ((TC1)VF(g, 0x8c))(g, 0, (DWORD)v);
    return (((TC2)VF(g, 0x180))(g, 0, (DWORD)v, 0xc1200000u) & 0xff) != 0;
}
// The base's map has three names: C03 C04 C05 C07, then C08, then C02 and C09.
static int map_area(const char *nm) { return !strcmp(nm, "ActivateMapMenu") || !strcmp(nm, "ActivateMapSelector") || !strcmp(nm, "ActivateGoToAnotherZone"); }
static int g_mapspot;                                           // test: mapspot <p> puts that player on the base's map area
static void map_spot(DWORD t) { DWORD p = 0, g = R(t + 0x44); char nm[48] = {0}; float m[9], q[3] = {0}; if (!g || !rdmem(g + 4, &p, 4) || !rdmem(p, nm, 47) || !map_area(nm)) return; getpos(g, m, q); logf("map area '%s' at %.0f %.0f %.0f: player %d goes there", nm, q[0], q[1], q[2], g_mapspot); put_hero(g_mapspot, q); g_mapspot = 0; }
// C01A: the area 'BlowUpStairs' at the foot of the fire escape blows up the stairs as soon as player 1 walks in, and player 2, still up there, cannot come down
// (owner, 2026-12-23: it must wait until both have come down). While a living player who still plays stands higher than the street (y 18), the area is not looked at,
// so it stays "nobody inside" and fires the first time somebody is in it after both are down ---
static int stairs_wait(DWORD t) {
    static DWORD last, told; DWORD g, p = 0, h; char nm[16] = {0}; float m[9], q[3]; int k, up = 0;
    if (!hero_of(2) || !in_level("C01A") || !(g = R(t + 0x44)) || !rdmem(g + 4, &p, 4) || !rdmem(p, nm, 13) || strcmp(nm, "BlowUpStairs")) return 0;
    if (*(BYTE *)(t + 0x5e)) return 0;                                       // already fired
    for (k = 1; k < 3; k++) { h = hero_of(k); if (!h || is_dead(h) || g_out[k]) continue; q[1] = 0; getpos(h, m, q); if (q[1] > 60.0f) up |= k; }
    if (up && (last != t || GetTickCount() - told > 5000)) { last = t; told = GetTickCount(); logf("C01A: the stairs wait, still up: %s", up == 3 ? "both players" : up == 1 ? "player 1" : "player 2"); }
    if (!up && last == t) { last = 0; logf("C01A: both players are down, the stairs may blow up"); }
    return up != 0;
}
static void __fastcall hInside(DWORD t, DWORD edx) {
    DWORD h1 = hero_of(1), h2 = hero_of(2); char nm[48] = {0}; DWORD p = 0; int was;
    if (g_mapspot && hero_of(g_mapspot)) map_spot(t);
    if (g_areaon && stairs_wait(t)) return;
    if (h1 && on_pad(1) && in_area(t, h1)) { char mn[48] = {0}; if (rdmem(R(t + 0x44) + 4, &p, 4)) rdmem(p, mn, sizeof mn - 1); if (map_area(mn)) g_mapin[1] = GetTickCount(); }
    if (g_areaon && h1 && h2 && !is_dead(h2) && !g_out[2] && !in_level("C02A") && ((TC0)(0x004AF6D0u + g_delta))(t, edx) == h1 && in_area(t, h2)) {
        DWORD to = R(t + 0x4c), me = to && to == id_of(h1);              // an area that tells the hero himself (C05A 'KillBox'): tell the one who walked in
        was = *(BYTE *)(t + 0x5e); if (me) *(DWORD *)(t + 0x4c) = id_of(h2); ((TC1)(0x004AF500u + g_delta))(t, edx, h2); if (me) *(DWORD *)(t + 0x4c) = to; *(BYTE *)(t + 0x5f) = 0;
        if (rdmem(R(t + 0x44) + 4, &p, 4)) rdmem(p, nm, sizeof nm - 1); if (map_area(nm)) g_mapin[2] = GetTickCount(); if (!was) { g_popen[2] = GetTickCount(); logf("area: player 2 walked into '%s' (%08lx)", nm, t); }
        return;
    }
    o_inside(t, edx);
}
static void patch_area(void) {                               // at the start, not with player 2: in single player the pad needs to know about the map too
    void **slot = (void **)(0x00690E48u + g_delta); if (R((DWORD)slot) == 0x004AFC30u + g_delta) { swap_ptr(slot, hInside, (void **)&o_inside); logf("area: player 2 counts"); } else logf("area: unexpected slot");
}
// --- freezing water (ZDamageBox2, C08A 'Box_Water'): hurts only the objects linked to it in the level, hero 1. Player 2 gets the same rule with timers of his own ---
static TC0 o_dmg2; static int g_wateron = 1; static struct { DWORD t, seen; float in, out, acc; } g_wet[8];
static struct { DWORD t, seen; int two; } g_zone[8];               // every zone that hurts player 1, for "is this body in the water"
static void zone_note(DWORD t, int two) { int i, k = 0; for (i = 0; i < 8; i++) { if (g_zone[i].t == t) { k = i; break; } if (g_zone[i].seen < g_zone[k].seen) k = i; } g_zone[k].t = t; g_zone[k].two = two; g_zone[k].seen = GetTickCount(); }
// A player revived inside such a zone would be hit again at once (it does not forget while the body lies there): put him where the one who helped him stands (owner, 2026-12-19) and give him the full time again
static void put_hero(int p, float *pos);
static void leave_water(DWORD h, DWORD helper) {
    int i, k; float m[9], q[3] = {0}; for (i = 0; i < 8; i++) if (g_zone[i].t && GetTickCount() - g_zone[i].seen < 5000 && in_area(g_zone[i].t, h)) break; if (i == 8) return;
    for (k = 0; k < 8; k++) { if (g_wet[k].t == g_zone[i].t && h == hero_of(2)) g_wet[k].in = g_wet[k].out = g_wet[k].acc = 0; }
    if (g_zone[i].two && h == hero_of(1)) { DWORD t = g_zone[i].t; *(float *)(t + 0x8b) = 0; *(float *)(t + 0x8f) = 0; *(float *)(t + 0x9b) = 0; }
    getpos(helper, m, q); q[1] += 100; logf("revive: player %d lay in water, put beside the other one", h == hero_of(1) ? 1 : 2); put_hero(h == hero_of(1) ? 1 : 2, q);
}
static void __fastcall hDmg2(DWORD t, DWORD edx) {
    static const char nMsg[] = "DamageInfo", nFile[] = "coop"; DWORD h1 = hero_of(1), h2 = hero_of(2), l = R(t + 0x48), it[4] = {0}, ref, db, msg, now = GetTickCount(); int i, k = 0, mine = 0, n = 0; float dt, hp;
    o_dmg2(t, edx); if (!g_wateron || !(R(t + 0x54) & 0xff) || !l || !h1 || !h2 || !(db = DB())) return;
    for (((TC1)VF(l, 0x4c))(l, 0, (DWORD)it), ref = ((TC1)VF(l, 0x5c))(l, 0, (DWORD)it); it[0] && n < 64; ref = ((TC1)VF(l, 0x5c))(l, 0, (DWORD)it), n++) { DWORD o = ((TC1)VF(db, 0x58))(db, 0, ref); if (o == h1) mine = 1; if (o == h2) return; }
    if (!mine) return; zone_note(t, 1);
    for (i = 0; i < 8; i++) { if (g_wet[i].t == t) { k = i; break; } if (g_wet[i].seen < g_wet[k].seen) k = i; }
    if (g_wet[k].t != t || now - g_wet[k].seen > 2000) { memset(&g_wet[k], 0, sizeof g_wet[k]); g_wet[k].t = t; logf("water: zone %08lx hurts player 1; after %.1f s inside, %.1f health %.1f times a second, forgets after %.1f s", t, RF(t + 0x50), RF(t + 0x93), RF(t + 0x97), RF(t + 0x87)); }
    g_wet[k].seen = now; dt = RF(R(VA_G_ENGINE) + 0x48);
    if (is_dead(h2) || g_out[2]) { g_wet[k].in = g_wet[k].out = g_wet[k].acc = 0; return; }
    if (!in_area(t, h2)) { g_wet[k].out += dt; if (g_wet[k].out > RF(t + 0x87)) g_wet[k].in = g_wet[k].out = 0; return; }
    if (g_wet[k].in == 0) logf("water: player 2 is in"); g_wet[k].in += dt; if (g_wet[k].in <= RF(t + 0x50)) return;
    g_wet[k].acc += dt; if (RF(t + 0x97) <= 0 || g_wet[k].acc <= 1.0f / RF(t + 0x97)) return;
    *(DWORD *)(t + 0x7f) = R(t + 0x93); hp = RF(h2 + 0x7ff); msg = ((TC4)VF(db, 0x114))(db, 0, (DWORD)nMsg, 0, (DWORD)nFile, 5) & 0xffff; ((TC3)VF(h2, 0x128))(h2, 0, msg, t + 0x57, 0);
    g_wet[k].acc = g_wet[k].out = 0; logf("water: cold hurts player 2, health %.0f -> %.0f", hp, RF(h2 + 0x7ff));
}
static TC0 o_dmg1;                                              // ZDamageBox (C07B): the same idea, one hit every +0x50 seconds
static void __fastcall hDmg1(DWORD t, DWORD edx) {
    static const char nMsg[] = "DamageInfo", nFile[] = "coop"; DWORD h1 = hero_of(1), h2 = hero_of(2), l = R(t + 0x84), it[4] = {0}, e, db = DB(), msg; int mine = 0, n = 0, fire; float hp;
    fire = RF(t + 0x4c) + RF(R(VA_G_ENGINE) + 0x48) >= RF(t + 0x50); o_dmg1(t, edx); if (!fire || !g_wateron || !l || !h1 || !h2 || !db) return;
    for (((TC1)VF(l, 0x4c))(l, 0, (DWORD)it), e = ((TC1)VF(l, 0x5c))(l, 0, (DWORD)it); it[0] && n < 64; e = ((TC1)VF(l, 0x5c))(l, 0, (DWORD)it), n++) { if (R(e + 4) == h1) mine = 1; if (R(e + 4) == h2) return; }
    if (!mine) return; zone_note(t, 0); if (is_dead(h2) || g_out[2] || !in_area(t, h2)) return;
    hp = RF(h2 + 0x7ff); msg = ((TC4)VF(db, 0x114))(db, 0, (DWORD)nMsg, 0, (DWORD)nFile, 6) & 0xffff; ((TC3)VF(h2, 0x128))(h2, 0, msg, t + 0x54, 0);
    logf("water: zone %08lx hurts player 2, health %.0f -> %.0f", t, hp, RF(h2 + 0x7ff));
}
static void patch_water(void) {
    void **s1 = (void **)(0x006B6790u + g_delta); if (R((DWORD)s1) == 0x005DB180u + g_delta) swap_ptr(s1, hDmg1, (void **)&o_dmg1); else logf("water: unexpected slot 1");
    void **slot = (void **)(0x006B688Cu + g_delta); if (R((DWORD)slot) == 0x005DBA60u + g_delta) { swap_ptr(slot, hDmg2, (void **)&o_dmg2); logf("water: hurts player 2 too"); } else logf("water: unexpected slot");
}
static void patch_rules3(void) {
    void **s1 = (void **)(0x006A16F8u + g_delta), **s2 = (void **)(0x006A1D14u + g_delta), **ct = (void **)(0x006B2A74u + g_delta); static int done; int n = 0; if (done) return; done = 1;
    if (R((DWORD)s1) == 0x00536C70u + g_delta && R((DWORD)s2) == 0x00536C70u + g_delta) { swap_ptr(s1, hSndPos, (void **)&o_sndpos); swap_ptr(s2, hSndPos, NULL); n++; }
    n += patch_call(0x00536AF8u, 0x005359F0u, hSndRoom, "sound room"); n += patch_call(0x00518B67u, 0x005172E0u, hCarPush, "car push"); n += patch_call(0x005E31EDu, 0x005C2940u, hGateOpen, "gate"); n += patch_call(0x00550FDCu, 0x005F56F0u, hVmRun, "script run");
    if (R((DWORD)ct) == 0x005BACC0u + g_delta) { swap_ptr(ct, hCare02, (void **)&o_care02); n++; }
    n += patch_musicdead(); logf("rules 3: %d of 7 patches on", n); patch_render();
#ifdef FF_TUTORIAL
    patch_tutorial();             // C01A medkit and molotov for player 2: built, NOT tested (owner: not now), so off in every build
#endif
    patch_track(); patch_water(); patch_graph(); logf("C01A stairs blast for both: %d", patch_call(0x005B9EDAu, 0x0058B9C0u, hStairsHurt, "stairs blast"));
}
static void patch_rules2(void) {
    void **slot = (void **)(0x006B4C24u + g_delta); static int done; int n = 0; g_sewnew = 1; if (done) return; done = 1;
    n += patch_call(0x00597846u, 0x00597A20u, hOwned, "owned"); n += patch_call(0x0058DA49u, 0x00592410u, hHeal, "heal");
    if (R((DWORD)slot) == 0x005CB9F0u + g_delta) { swap_ptr(slot, hFollow, (void **)&o_follow); n++; } else logf("follow camera: unexpected slot");
    logf("rules 2: %d of 3 patches on", n); patch_rules3();
}
