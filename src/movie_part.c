// --- player 2 in the cutscenes (owner, 2026-12-19): the movies are scenes of their own, with their own Chris. ---
// A CCutSequence starts a list of actors with 0x004b2470(list); each one is found or cloned by 0x004b4990(name, list, info), which returns its id, then gets
// its animation: info +0x0d id, +0x11 first and +0x15 last frame, +0x1a "only these frames", +0x1d "has an animation". Player 2 = one more clone of Chris with the same animation.
static DWORD body_in(DWORD o);
typedef DWORD(__fastcall *BINDFN)(DWORD, DWORD, DWORD, DWORD, DWORD);
typedef struct { DWORD id, info; char name[40]; } BIND; static BIND g_bind[160]; static int g_nbind;
typedef struct { DWORD act, twin; } TWIN; static TWIN g_twins[16];       // ids, not addresses: the game deletes actors by itself
static int g_twin = 1, g_castlog, g_litlog = 6; static float g_twoff[2] = {0.0f, 0.0f};
static void obj_name(DWORD o, char *out, size_t n) { out[0] = 0; if (o && R(o + 4)) rdmem(R(o + 4), out, (DWORD)n - 1); out[n - 1] = 0; }
static DWORD body_in(DWORD o) { return o ? ((DWORD(__stdcall *)(DWORD))(0x004B48C0u + g_delta))(o) : 0; }
static int in_movie(void) { char b[96]; scene_name(b); return !_strnicmp(b, "SCENES\\Cutscenes", 16); }
static int is_chris(const char *n) { return !_strnicmp(n, "Chris", 5) || !_stricmp(n, "Hero") || !_strnicmp(n, "Hero_", 5); }
static DWORD __fastcall hBind(DWORD self, DWORD edx, DWORD name, DWORD list, DWORD info) {
    DWORD id = ((BINDFN)(0x004B4990u + g_delta))(self, 0, name, list, info); BIND *b;
    if (g_nbind < 160 && name) { b = &g_bind[g_nbind++]; b->id = id; b->info = info; memset(b->name, 0, sizeof b->name); { int k; for (k = 0; k < 39; k++) if (!rdmem(name + k, b->name + k, 1) || !b->name[k]) break; b->name[k] = 0; } }
    return id;
}
// Where he stands: in most movies one fixed place beside Chris; in those with many shots (cam = 1) beside him as the camera of the shot sees it, on the side with more room.
typedef struct { const char *movie; int cam; float side, back; } TWPLACE;
static const TWPLACE g_places[] = {{"MC10", 0, 0, 70}, {"MC09", 1, 0, 0}, {"MC07", 1, 0, 0}, {"MC01A", 0, -70, 0}, {"", 0, -70, 0}};       // last = every other movie
static int g_twset; static const TWPLACE *movie_place(void) { char b[96]; size_t i; const char *m; scene_name(b); m = strstr(b, "\\FF_"); for (i = 0; i + 1 < sizeof g_places / sizeof *g_places; i++) if (m && !strncmp(m + 4, g_places[i].movie, strlen(g_places[i].movie)) && m[4 + strlen(g_places[i].movie)] == '\\') break; return &g_places[i]; }
static float dot3(const float *a, const float *b) { return a[0] * b[0] + a[1] * b[1] + a[2] * b[2]; }
static void twin_spot(DWORD self, DWORD act) {
    const TWPLACE *pl = movie_place(); DWORD cam, o; float cm[9], cp[3], am[9], ap[3], om[9], op[3], d[3], ri[3], w[3], best = -1, sc, x, len; int k, sg, up = 1, fw = 0, rt; if (g_twset) return;
    g_twoff[0] = pl->side; g_twoff[1] = pl->back; cam = pl->cam ? obj_of(R(self + 0x84)) : 0; if (!pl->cam) return; g_twoff[0] = -70; if (!cam) return;
    getpos(cam, cm, cp); getpos(act, am, ap); for (k = 0; k < 3; k++) d[k] = ap[k] - cp[k];
    for (k = 0; k < 3; k++) if (fabs(cm[3 * k + 1]) > fabs(cm[3 * up + 1])) up = k;           // the camera's axes: the steepest is up, of the others the one towards the actor is the view
    fw = -1; for (k = 0; k < 3; k++) if (k != up && (fw < 0 || fabs(dot3(d, cm + 3 * k)) > fabs(dot3(d, cm + 3 * fw)))) fw = k; rt = 3 - up - fw;
    ri[0] = cm[3 * rt]; ri[1] = 0; ri[2] = cm[3 * rt + 2]; len = (float)sqrt(dot3(ri, ri)); if (len < 0.2f) return; ri[0] /= len; ri[2] /= len; x = dot3(d, ri);
    for (sg = -1; sg < 2; sg += 2) {
        for (k = 0; k < 3; k++) w[k] = ap[k] + sg * 62 * ri[k]; sc = x * sg < 0 ? 130.0f : 110.0f;        // towards the middle of the picture is a little better
        for (k = 0; k < g_nbind; k++) { o = obj_of(g_bind[k].id); if (!o || o == act || !body_in(o)) continue; getpos(o, om, op); op[0] -= w[0]; op[1] = 0; op[2] -= w[2]; len = (float)sqrt(dot3(op, op)); if (len < sc) sc = len; }
        if (sc > best) { best = sc; g_twoff[0] = sg * 62 * dot3(ri, am); g_twoff[1] = sg * 62 * dot3(ri, am + 6); }
    }
    logf("movie: beside him as the camera sees it: side %.0f back %.0f, room %.0f, he is %.0f from the camera", g_twoff[0], g_twoff[1], best, sqrt(dot3(d, d)));
}
static int in_van(DWORD act) { float m[9], p[3]; if (strcmp(movie_place()->movie, "MC01A")) return 0; getpos(act, m, p); return p[0] > -36 && p[0] < -26; }      // opening movie: the van has two seats, for the two brothers
static void twin_place(DWORD act, DWORD tw) {    // beside the actor: so many units along his own two level axes
    float m[9], p[3]; int k; DWORD base = R(act + 8); rdmem(base, m, 36); rdmem(base + 0x24, p, 12); for (k = 0; k < 3; k++) p[k] += m[k] * g_twoff[0] + m[6 + k] * g_twoff[1];
    ((TC2)VF(tw, 0x74))(tw, 0, (DWORD)m, (DWORD)p);
}
static void twin_light(DWORD tw) {               // what 0x004b4990 does to its own clones: movable (0x004dbe30), known to the lights (0x004dbb00), flag 0x2000000; without it the copy is black
    DWORD node = R(tw + 8), up, o; int k; for (k = 0; node && k < 400; k++) {
        up = R(node + 0x50); if (!up || !(R(up + 0x3c) & 0x40040000)) ((TC1)(0x004DBE30u + g_delta))(node, 0, 1);
        o = R(node + 0x54); if (o && (R(R(o + 0xc) + 0x23) & 0x800000)) ((TC1)(0x004DBB00u + g_delta))(node, 0, 1);
        ((TC2)(0x004DC630u + g_delta))(node, 0, 0x2000000, 0); if (!is_group(tw)) break; ((TC1)VF(tw, 0x50))(tw, 0, (DWORD)&node);
    }
}
// Every character has his own list of lights (manager at database+0x5d35, vtable 0x0068ece4: +8 read by handle, +0xc work buffer, +0 set from that buffer; handle at node+0x68).
static int light_list(DWORD node, DWORD *out) { DWORD mg = R(DB() + 0x5d35), n = 0, l; if (!mg || !node || !R(node + 0x68)) return -1; l = ((TC2)VF(mg, 8))(mg, 0, (DWORD)&n, R(node + 0x68)); if (n > 32 || (n && (!l || !rdmem(l, out, 4 * n)))) return -1; return (int)n; }
static void twin_lights(DWORD act, DWORD tw) {    // the copy gets the lights of the actor
    DWORD a = body_in(act), t = body_in(tw), la[32], lt[32], mg = R(DB() + 0x5d35), max = 0, buf; int n, m; if (!a || !t || !mg) return; a = R(a + 8); t = R(t + 8);
    n = light_list(a, la); m = light_list(t, lt); if (n < 1 || m < 0 || (n == m && !memcmp(la, lt, 4 * n))) return;
    buf = ((TC1)VF(mg, 0xc))(mg, 0, (DWORD)&max); if (!buf || (DWORD)n > max) return; g_step = "twin lights"; memcpy((void *)buf, la, 4 * n); ((TC2)VF(mg, 0))(mg, 0, n, t); g_step = "idle";
    if (g_litlog > 0) { g_litlog--; logf("movie: lights of player 2 %d -> %d of %d", m, light_list(t, lt), n); }
}
static DWORD rooms_of(DWORD node) { DWORD mg = R(DB() + 8), i = R(node + 0x5c) & 0xffff; return i && mg ? ((TC1)VF(mg, 0x5c))(mg, 0, i) : 0; }
// A movable object keeps the rooms it stands in (entry: up to 6 rooms, count at +0x1c). A copy that got none (FF_RB02) is missed by every moving light: put it in the actor's rooms (0x004d95f0).
typedef DWORD(__fastcall *ROOMFN)(DWORD, DWORD, DWORD, float);
static void twin_rooms(DWORD act, DWORD tw) {
    DWORD a = R(act + 8), t = R(tw + 8), ea = rooms_of(a), et = rooms_of(t), i, n; if (!ea || (R(t + 0x3c) & 0x200c00) || (et && (R(et + 0x1c) & 0xff))) return;
    n = R(ea + 0x1c) & 0xff; if (!n || n > 6) return; g_step = "twin rooms"; for (i = 0; i < n; i++) { ea = rooms_of(a); if (ea && R(ea + 4 * i)) ((ROOMFN)(0x004D95F0u + g_delta))(t, 0, R(ea + 4 * i), 1.0f); }
    et = rooms_of(t); t = body_in(tw); if (t) ((TC2)(0x004DC630u + g_delta))(R(t + 8), 0, 0x2000000, 0); g_step = "idle"; logf("movie: player 2 put in %lu rooms, now %lu", n, et ? R(et + 0x1c) & 0xff : 0);
}
static void twin_play(DWORD self, BIND *b) {
    static const char nm[] = "ChrisP2"; DWORD act = obj_of(b->id), body = body_in(act), tw = 0, tb, i; int k, fresh = 0; TWIN *t = 0; if (!act || !body || in_van(act)) return;
    for (k = 0; k < 16; k++) if (g_twins[k].act == b->id && (tw = obj_of(g_twins[k].twin)) != 0) { t = &g_twins[k]; break; }
    if (!t) { for (k = 0; k < 16; k++) if (!g_twins[k].act || !obj_of(g_twins[k].act)) { t = &g_twins[k]; break; } if (!t) return; g_step = "twin clone"; tw = ((TC5)VF(act, 0x1b8))(act, 0, parent_of(act), 0, (DWORD)nm, 0, 1); if (!tw) { logf("movie: no copy of '%s'", b->name); g_step = "idle"; return; } t->act = b->id; t->twin = id_of(tw); fresh = 1; }
    g_step = "twin place"; twin_spot(self, act); twin_place(act, tw); if (fresh) { g_step = "twin init"; ((TC0)VF(tw, 0x1c8))(tw, 0); g_step = "twin light"; twin_light(tw); }
    ((TC1)VF(tw, 0xbc))(tw, 0, 0); tb = body_in(tw); if (!tb) { logf("movie: the copy of '%s' has no body", b->name); g_step = "idle"; return; } if (fresh) ((TC1)VF(tb, 0x2f8))(tb, 0, 1);
    i = b->info; g_step = "twin anim";
    if (i && (R(i + 0x1d) & 0xff)) {
        if (!(R(i + 0x1a) & 0xff)) ((TC2)VF(tb, 0x22c))(tb, 0, R(i + 0xd), 0x11); else ((TC4)VF(tb, 0x224))(tb, 0, R(i + 0xd), 0x11, R(i + 0x11), R(i + 0x15));
        ((TC1)VF(tb, 0x32c))(tb, 0, 1);
    }
    if (i && (R(i + 0x1a) & 0xff)) { ((TC3)VF(tw, 0x128))(tw, 0, R(self + 0x5a) & 0xffff, (DWORD)(int)RF(i + 0x11), 0); ((TC3)VF(tw, 0x128))(tw, 0, R(self + 0x5c) & 0xffff, (DWORD)(int)RF(i + 0x15), 0); ((TC3)VF(tw, 0x128))(tw, 0, R(self + 0x5e) & 0xffff, 0, 0); }
    twin_rooms(act, tw); twin_lights(act, tw); g_step = "idle"; logf("movie: player 2 %s beside '%s', copy %08lx body %08lx", fresh ? "appears" : "goes on", b->name, tw, tb);
}
static int g_auto;      // co-op on (set further down)
static DWORD __fastcall hSeqActors(DWORD self, DWORD edx, DWORD list) {
    DWORD r, o, body; int k, n; char sq[40], ln[40]; float m[9], p[3]; g_nbind = 0; r = ((TCX1)(0x004B2470u + g_delta))(self, 0, list); n = g_nbind;
    if (g_castlog) { obj_name(R(self + 0x44), sq, sizeof sq); obj_name(list, ln, sizeof ln); logf("cut: sequence '%s' list '%s' %d actors", sq, ln, n);
        for (k = 0; k < n; k++) { o = obj_of(g_bind[k].id); body = body_in(o); if (!o) { logf("cut:   '%s' none", g_bind[k].name); continue; } memset(p, 0, 12); getpos(o, m, p); logf("cut:   '%s' %08lx body %08lx at %.0f %.0f %.0f anim %08lx %d", g_bind[k].name, o, body, p[0], p[1], p[2], g_bind[k].info ? R(g_bind[k].info + 0xd) : 0, g_bind[k].info ? (int)(R(g_bind[k].info + 0x1d) & 0xff) : 0); } }
    if (g_twin && g_auto && g_players > 1 && in_movie()) for (k = 0; k < n; k++) if (is_chris(g_bind[k].name)) twin_play(self, &g_bind[k]);
    return r;
}
// The engine's UpdateLightList (0x00640590, called once a frame from 0x0064035e, before drawing) takes the moving lights off every object they do not reach and adds them to the others:
// right after it the copy gets the actor's lights again. Done at any other moment (every 200 ms at first) the copy flickers.
static DWORD g_litok, g_litbad, g_litrun;
static int same_lights(DWORD act, DWORD tw) { DWORD la[32], lt[32]; int n = light_list(R(body_in(act) + 8), la), m = light_list(R(body_in(tw) + 8), lt), i, j; if (n != m) return 0; for (i = 0; i < n; i++) { for (j = 0; j < m && lt[j] != la[i]; j++); if (j == m) return 0; } return 1; }
static void lit_count(DWORD act, DWORD tw) { if (!body_in(act) || !body_in(tw)) return; if (same_lights(act, tw)) { g_litok++; return; } g_litbad++; if (g_litlog > 0) { DWORD l[32]; g_litlog--; logf("light count: frame %lu actor %d copy %d lights, handles %lx %lx", g_litrun, light_list(R(body_in(act) + 8), l), light_list(R(body_in(tw) + 8), l), R(R(body_in(act) + 8) + 0x68), R(R(body_in(tw) + 8) + 0x68)); } }
static void __fastcall hLightList(DWORD self, DWORD edx) {
    int k; DWORD a, t; ((TC0)(0x00640590u + g_delta))(self, 0); g_litrun++;
    for (k = 0; k < 16; k++) if (g_twins[k].act && (a = obj_of(g_twins[k].act)) != 0 && (t = obj_of(g_twins[k].twin)) != 0 && shown(a) && shown(t)) { twin_rooms(a, t); twin_lights(a, t); }
}
static void movie_tick(void) {      // when the game takes Chris away, his companion goes too
    int k; DWORD a, t; for (k = 0; k < 16; k++) { if (!g_twins[k].act) continue; t = obj_of(g_twins[k].twin); if (!t) { memset(&g_twins[k], 0, sizeof g_twins[k]); continue; } a = obj_of(g_twins[k].act); if (a && shown(a)) { lit_count(a, t); continue; } if (shown(t)) { ((TC1)VF(t, 0xbc))(t, 0, 1); logf("movie: player 2 leaves with his actor"); } if (!a) g_twins[k].act = 0; }
}
static void lights_of(DWORD node, const char *who) {
    DWORD mg = R(DB() + 0x5d35), cnt = 0, list, i, l; char x[40]; float m[9], p[3]; if (!mg || !node) return; list = ((TC2)VF(mg, 8))(mg, 0, (DWORD)&cnt, R(node + 0x68)); logf("cmp %s handle %08lx manager vt %08lx lights %lu", who, R(node + 0x68), R(mg) - g_delta, cnt);
    for (i = 0; list && i < cnt && i < 24; i++) { l = R(list + 4 * i); if (!l) continue; obj_name(R(l + 0x54), x, sizeof x); memset(p, 0, 12); if (R(l + 0x54)) getpos(R(l + 0x54), m, p); logf("cmp %s light %lu '%s' node %08lx flags %08lx +58 %02lx at %.0f %.0f %.0f", who, i, x, l, R(l + 0x3c), R(l + 0x58) & 0xff, p[0], p[1], p[2]); }
}
static void show_rooms(DWORD node, const char *who) { DWORD e = rooms_of(node), i, n; char x[40]; if (!e) { logf("cmp %s no room entry", who); return; } n = R(e + 0x1c) & 0xff; logf("cmp %s rooms %lu fixed %08lx", who, n, R(e + 0x18)); for (i = 0; i < n && i < 6; i++) { obj_name(R(e + 4 * i), x, sizeof x); logf("cmp %s room %lu %08lx '%s'", who, i, R(e + 4 * i), x); } }
static void twin_cmp(void) {       // twincmp: the parts of Chris and of his copy side by side, then the numbers in which their bodies differ
    int k, j; for (k = 0; k < 16; k++) { DWORD a = obj_of(g_twins[k].act), t = obj_of(g_twins[k].twin), n1, n2, b1, b2; char x[40]; if (!a || !t) continue;
        for (j = 0, n1 = R(a + 8), n2 = R(t + 8); j < 40 && (n1 || n2); j++) {
            for (b1 = n1, b2 = 0; b2 < 2; b2++, b1 = n2) if (b1) { obj_name(R(b1 + 0x54), x, sizeof x); logf("cmp %d %s '%s' node %08lx flags %08lx +58 %02lx +64 %08lx +68 %08lx mesh %08lx obj %08lx class %08lx", j, b2 ? "copy " : "actor", x, b1, R(b1 + 0x3c), R(b1 + 0x58) & 0xff, R(b1 + 0x64), R(b1 + 0x68), R(b1 + 0x6c), R(b1 + 0x54), R(b1 + 0x54) ? R(R(R(b1 + 0x54) + 0xc) + 0x23) : 0); if (b1) logf("cmp %d %s room %04lx centre %.0f %.0f %.0f size %.0f %.0f %.0f", j, b2 ? "copy " : "actor", R(b1 + 0x5c) & 0xffff, RF(b1 + 0x30), RF(b1 + 0x34), RF(b1 + 0x38), RF(b1 + 0x40), RF(b1 + 0x44), RF(b1 + 0x48)); }
            if (n1) ((TC1)VF(a, 0x50))(a, 0, (DWORD)&n1); if (n2) ((TC1)VF(t, 0x50))(t, 0, (DWORD)&n2); }
        show_rooms(R(a + 8), "actor"); show_rooms(R(t + 8), "copy "); lights_of(R(body_in(a) + 8), "actor"); lights_of(R(body_in(t) + 8), "copy "); }
}
static int movie_cmd(const char *b) {     // movie <code> | twin <0|1> <side> <back> | cast <0|1>
    if (!strncmp(b, "twincmp", 7)) { twin_cmp(); return 1; }
    if (!strncmp(b, "twin", 4)) { g_twset = sscanf_s(b + 4, "%d %f %f", &g_twin, &g_twoff[0], &g_twoff[1]) == 3; logf("twin %d, side %.0f back %.0f", g_twin, g_twoff[0], g_twoff[1]); { int k; DWORD a, t; float m[9], p[3]; for (k = 0; k < 16; k++) if ((a = obj_of(g_twins[k].act)) != 0 && (t = obj_of(g_twins[k].twin)) != 0) { twin_place(a, t); getpos(a, m, p); logf("twin %d: actor %.0f %.0f %.0f side %.2f %.2f %.2f back %.2f %.2f %.2f", k, p[0], p[1], p[2], m[0], m[1], m[2], m[6], m[7], m[8]); getpos(t, m, p); logf("twin %d: copy %.0f %.0f %.0f", k, p[0], p[1], p[2]); } } return 1; }
    if (!strncmp(b, "litcount", 8)) { logf("light count: same %lu, different %lu, updates %lu", g_litok, g_litbad, g_litrun); g_litok = g_litbad = g_litrun = 0; g_litlog = 60; return 1; }
    if (!strncmp(b, "cast", 4)) { g_castlog = atoi(b + 4); logf("cast log %d", g_castlog); return 1; }
    return 0;
}
static void patch_movie(void) { int n = patch_call(0x004B2580u, 0x004B4990u, hBind, "cut actor"); n += patch_call(0x004B4313u, 0x004B2470u, hSeqActors, "cut list"); n += patch_call(0x0064035Eu, 0x00640590u, hLightList, "light list"); logf("cutscenes: %d of 3 patches on", n); }   // before any level loads
