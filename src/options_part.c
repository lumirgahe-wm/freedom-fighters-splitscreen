// --- split screen options (owner, 2026-12-19): damage between the two players, and how each of them looks ---
static int g_ffire, g_hitlog; static TCX1 o_takehit; static DWORD g_ffhits;
// Both ways a hit reaches a hero, bullets (+0x668, 0x005936B0) and the rest (+0x664, 0x00593220), ignore it when the attacker's team number (+0x54 -> +4) is the hero's own.
static DWORD friendly_hit(TCX1 orig, DWORD h, DWORD info, DWORD src) {
    BYTE fake[256]; DWORD a, t, r, h1 = hero_of(1), h2 = hero_of(2); float before;
    if (!g_ffire || !h1 || !h2 || !src || !(a = obj_of(src)) || a == h || (a != h1 && a != h2) || (h != h1 && h != h2) || !(t = R(a + 0x54)) || !rdmem(t, fake, sizeof fake)) return orig(h, 0, info);
    *(DWORD *)(fake + 4) = 99; before = RF(h + 0x7ff); *(DWORD *)(a + 0x54) = (DWORD)fake; r = orig(h, 0, info); *(DWORD *)(a + 0x54) = t;
    if (g_ffhits++ < 40) logf("friendly fire: player %d hits player %d, health %.0f -> %.0f", a == h1 ? 1 : 2, h == h1 ? 1 : 2, before, RF(h + 0x7ff)); return r;
}
static DWORD __fastcall hTakeHit(DWORD h, DWORD edx, DWORD info) {
    DWORD h1 = hero_of(1), h2 = hero_of(2);
    if (g_hitlog > 0 && info) { DWORD s = obj_of(R(info)); g_hitlog--; logf("takehit: hero %d from %08lx (%s) kind %lu %lu %lu, power %.1f, health %.0f", h == h1 ? 1 : 2, s, s == h1 ? "P1" : s == h2 ? "P2" : "-", R(info + 4), R(info + 8), R(info + 12), RF(info + 40), RF(h + 0x7ff)); }
    return friendly_hit(o_takehit, h, info, info ? R(info) : 0);
}
static int g_projlog(DWORD h, DWORD info) { DWORD s; if (g_hitlog <= 0 || !info) return 0; g_hitlog--; s = obj_of(R(info + 12)); logf("projhit: hero %d from %08lx (%s)", h == hero_of(1) ? 1 : 2, s, s == hero_of(1) ? "P1" : s == hero_of(2) ? "P2" : "-"); return 1; }
// A character's body is the mesh number at (+8) -> +0x6c. ZLNKOBJ +0x2d0 (0x00466360) takes the body of another character and fits the running animation to its bones;
// the multiplayer start (0x0058e720) uses the same number. Only the characters of the loaded level have their meshes in memory.
typedef struct { DWORD mesh, obj; char name[48]; int team, count; } LOOK; static void look_label(int k, char *out, size_t n);
static LOOK g_look[64]; static int g_nlook; static DWORD g_ownmesh[3], g_ownhero[3];
static DWORD mesh_of(DWORD o) { DWORD g = o ? R(o + 8) : 0; return g ? R(g + 0x6c) : 0; }
static void look_name(DWORD o, char *out, size_t n) { DWORD q = o, p; char s[48]; int i; out[0] = 0; for (i = 0; q && i < 2; i++, q = p) { s[0] = 0; if (R(q + 4)) rdmem(R(q + 4), s, 47); s[47] = 0; p = parent_of(q); if (s[0] && _stricmp(s, "ground")) { strcpy_s(out, n, s); return; } } strcpy_s(out, n, "?"); }
static void looks_scan(void) {       // every different body among the characters of this level
    DWORD ff = R(VA_G_FFGAME), n, i, a, t, m; int k; g_nlook = 0; if (!ff || !hero_of(1)) return; n = R(ff + 0x4b0);
    for (i = 0; i < n && i < 400; i++) {
        a = R(R(ff + 0x4b4 + 4 * i) + 4); if (!a || a == hero_of(1) || a == hero_of(2) || !(m = mesh_of(a))) continue;
        for (k = 0; k < g_nlook && g_look[k].mesh != m; k++) {} if (k < g_nlook) { g_look[k].count++; continue; } if (g_nlook == 64) continue;
        g_look[k].mesh = m; g_look[k].obj = a; g_look[k].count = 1; t = R(a + 0x54); g_look[k].team = t ? (int)R(t + 4) : -1; look_name(a, g_look[k].name, sizeof g_look[k].name); g_nlook++;
    }
}
static void set_mesh(int p, DWORD mesh) {
    static DWORD fake[8], geo[64]; DWORD h = hero_of(p), was; if (!h || !mesh) return; was = mesh_of(h);
    if (g_ownhero[p] != h) { g_ownhero[p] = h; g_ownmesh[p] = was; } if (was == mesh) return;
    memset(fake, 0, sizeof fake); memset(geo, 0, sizeof geo); fake[2] = (DWORD)geo; geo[0x6c / 4] = mesh;       // all it reads of the other character is this number
    g_step = "set mesh"; ((TCX1)VF(h, 0x2d0))(h, 0, (DWORD)fake); g_step = "idle"; logf("look: player %d mesh %08lx -> %08lx, now %08lx", p, was, mesh, mesh_of(h));
}
static void look_cmd(const char *s) {   // looks | look <p> <n, -1 = own>
    int p = 0, n = -1, k; looks_scan();
    if (sscanf_s(s, "%d %d", &p, &n) != 2) { logf("looks: %d, player 1 %08lx, player 2 %08lx", g_nlook, mesh_of(hero_of(1)), mesh_of(hero_of(2))); for (k = 0; k < g_nlook; k++) { char lb[56]; look_label(k, lb, sizeof lb); logf("label %d: %s", k, lb); }
    for (k = 0; k < g_nlook; k++) logf("look %d: mesh %08lx team %d x%d '%s' dress '%s'", k, g_look[k].mesh, g_look[k].team, g_look[k].count, g_look[k].name, R(g_look[k].obj + 0x58) ? (char *)R(g_look[k].obj + 0x58) : "-"); return; }
    if (p != 1 && p != 2) return; if (n < 0) { if (g_ownhero[p] == hero_of(p)) set_mesh(p, g_ownmesh[p]); } else if (n < g_nlook) { logf("look: player %d becomes '%s'", p, g_look[n].name); set_mesh(p, g_look[n].mesh); }
}
static void front_cmd(int p, float dist) { float m[9], q[3] = {0}; DWORD o = p == 1 || p == 2 ? hero_of(3 - p) : 0, c, b; if (!o) return; getpos(o, m, q); c = R(o + 0x84e); b = c ? R(c + 8) : 0; if (b) rdmem(b, m, 36); q[0] += m[0] * dist; q[1] += 100; q[2] += m[2] * dist; put_hero(p, q); }   // test: in front of the other one's camera
static DWORD by_path(const char *p);
static void tree_walk(DWORD o, int depth, int hidden) {     // "tree": the menu tree with the hidden parts too
    DWORD b; int i; char nm[32]; if (depth > 9 || !is_group(o)) return;
    for (b = R(o + 0x50), i = 0; b && i < 200 && g_wins < 700; b = R(b + 0x60), i++) { DWORD q = R(b + 0x54); if (!q) continue; nm[0] = 0; if (R(q + 4)) rdmem(R(q + 4), nm, 31); nm[31] = 0; g_wins++; logf("tree %*s%s%s %08lx vt %08lx class %08lx", depth * 2, "", nm, shown(q) ? "" : " (hidden)", q, R(q) - g_delta, R(R(q + 0xc) + 0x23)); if (hidden || depth > 1 || shown(q)) tree_walk(q, depth + 1, hidden); }
}
// --- the pause page ("Menu", a CLinkMenu) has an unused hidden button, QuickLoad ---
static DWORD child_named(DWORD o, const char *name) { DWORD b; int i; char nm[32]; if (!o || !is_group(o)) return 0; for (b = R(o + 0x50), i = 0; b && i < 400; b = R(b + 0x60), i++) { DWORD q = R(b + 0x54); if (!q) continue; nm[0] = 0; if (R(q + 4)) rdmem(R(q + 4), nm, 31); nm[31] = 0; if (!_stricmp(nm, name)) return q; } return 0; }
static DWORD by_path(const char *p) { char part[32]; int n; DWORD o = obj_of(gget("ZWINDOWSP1")); if (!o) o = obj_of(gget("StartupZWindows")); while (o && *p) { for (n = 0; *p && *p != '/' && n < 31; n++) part[n] = *p++; part[n] = 0; if (*p == '/') p++; o = child_named(o, part); } return o; }
static void w_text(DWORD w, const char *t) { if (w) ((TC1)VF(w, 0x284))(w, 0, (DWORD)t); }
static void w_hide(DWORD w, int hide) { if (w) ((TC1)VF(w, 0xbc))(w, 0, (DWORD)hide); }
static void w_pos(DWORD w, float x, float y) { float v[3] = {0}; v[0] = x; v[1] = y; if (w) ((TC1)VF(w, 0x70))(w, 0, (DWORD)v); }
static TC1 o_linkcmd;
// The page's four buttons and its back button. Page 0 = the game's own pause page with one more entry, page 1 = split screen options, built from the same buttons.
static const char *const g_bn[5] = {"Menu/Overlay/Buttons/Options", "Menu/Overlay/Buttons/RestartLevel", "Menu/Overlay/Buttons/EndGame", "Menu/Overlay/Buttons/QuickLoad", "Menu/Overlay/PCBackButton"};
static int g_optpage; static struct { char text[64]; DWORD nb[4]; float pos[3]; } g_optold[5]; static char g_opthead[64];
static char g_lookname[3][48]; static DWORD g_applyat;      // what each player chose (empty = himself)
static void get_text(DWORD w, char *out, size_t n) { DWORD t = w ? R(w + 0x97) : 0; memset(out, 0, n); if (t) { size_t k; for (k = 0; k + 1 < n; k++) { if (!rdmem(t + k, out + k, 1) || !out[k]) break; } out[k] = 0; } }
static void b_text(DWORD b, const char *t) { w_text(child_named(b, "Normal"), t); w_text(child_named(b, "Focus"), t); }
static int b_focused(DWORD b) { return b && shown(b) && shown(child_named(b, "Focus")); }
static void nice_name(const char *raw, int team, char *out, size_t n) {       // 'Soldier_Private_FA_GuardBaseRoof0008' -> 'SOLDIER PRIVATE'; level designers' own names ('BlowEmUp1') -> what he is
    static const char *const known[] = {"FreedomFighter", "Soldier", "Civilian", "The_Kid", "TheKid", "Isabella", "Troy", "Bagzton", "MrJones", "Tatarin", "Sergent", "Sniper", "Specialist", "Private", "ChessPlayer"};
    static const char *const shows[] = {"REBEL", "SOLDIER", "CIVILIAN", "THE KID", "THE KID", "ISABELLA", "TROY", "BAGZTON", "MR JONES", "TATARIN", "SERGEANT", "SNIPER", "SPECIALIST", "PRIVATE", "CHESS PLAYER"};
    char t[48]; const char *r; char *e; size_t k, i; strcpy_s(t, sizeof t, raw);
    for (k = 0; k < sizeof known / sizeof *known && _strnicmp(t, known[k], strlen(known[k])); k++) {}
    if (k == sizeof known / sizeof *known) { strcpy_s(out, n, team == 1 ? "SOLDIER" : team == 0 ? "REBEL" : "CIVILIAN"); return; }
    if ((e = strstr(t, "_FA")) != 0 || (e = strstr(t, "_WI")) != 0) *e = 0; r = t + strlen(known[k]); while (*r == '_') r++;
    if (*r >= '0' && *r <= '9') while ((*r >= '0' && *r <= '9') || *r == '_') r++;                   // the number of one of many alike
    if (!strncmp(r, "Sergent", 7)) r = "SERGEANT"; if (!strncmp(r, "Patrol", 6) || !strcmp(r, "MP")) r = "";
    sprintf_s(out, n, *r ? "%s %s" : "%s", shows[k], r); for (i = 0; out[i]; i++) out[i] = out[i] == '_' ? ' ' : (char)toupper((BYTE)out[i]);
}
static void look_label(int k, char *out, size_t n) { int q, same = 0, nr = 1; char a[48], b[48]; nice_name(g_look[k].name, g_look[k].team, a, sizeof a); for (q = 0; q < g_nlook; q++) { nice_name(g_look[q].name, g_look[q].team, b, sizeof b); if (q != k && !strcmp(a, b)) { same = 1; if (q < k) nr++; } } if (same) sprintf_s(out, n, "%s %d", a, nr); else strcpy_s(out, n, a); }
static int look_now(int p) { int k; DWORD m = mesh_of(hero_of(p)); if (g_ownhero[p] != hero_of(p) || m == g_ownmesh[p]) return -1; for (k = 0; k < g_nlook; k++) if (g_look[k].mesh == m) return k; return -1; }
static void opt_path(wchar_t *out) { wchar_t *e; wcscpy_s(out, MAX_PATH, g_cmdpath); e = wcsrchr(out, L'\\'); if (e) e[1] = 0; wcscat_s(out, MAX_PATH, GetEnvironmentVariableW(L"FFCOOP_DEAF", NULL, 0) ? L"coop_options_test.txt" : L"coop_options.txt"); }
static void opt_save(void) { wchar_t p[MAX_PATH]; char t[300]; DWORD n; HANDLE f; opt_path(p); f = CreateFileW(p, GENERIC_WRITE, 0, NULL, CREATE_ALWAYS, 0, NULL); if (f == INVALID_HANDLE_VALUE) return; sprintf_s(t, sizeof t, "friendlyfire=%d\r\nmgzoom=%d\r\nflag=%s\r\nlang=%s\r\nplayer1=%s\r\nplayer2=%s\r\ncontrol1=%d\r\ncontrol2=%d\r\n", g_ffire, g_mgzoom, g_flagcode[0] ? g_flagcode : "us", g_lang ? "es" : "en", g_lookname[1], g_lookname[2], g_want[1], g_want[2]); WriteFile(f, t, (DWORD)strlen(t), &n, NULL); CloseHandle(f); }
static void opt_load(void) {
    wchar_t p[MAX_PATH]; char t[300] = ""; DWORD n = 0; HANDLE f; char *q; int k; opt_path(p); f = CreateFileW(p, GENERIC_READ, FILE_SHARE_READ, NULL, OPEN_EXISTING, 0, NULL); if (f == INVALID_HANDLE_VALUE) return; ReadFile(f, t, sizeof t - 1, &n, NULL); CloseHandle(f); t[n] = 0;
    if ((q = strstr(t, "friendlyfire=")) != 0) g_ffire = q[13] == '1';
    if ((q = strstr(t, "mgzoom=")) != 0) g_mgzoom = q[7] == '1';
    if ((q = strstr(t, "flag=")) != 0) flag_cmd(q + 5);
    if ((q = strstr(t, "lang=")) != 0) g_lang = q[5] != 'e' || q[6] != 'n';
    if ((q = strstr(t, "control1=")) != 0) g_want[1] = atoi(q + 9); if ((q = strstr(t, "control2=")) != 0) g_want[2] = atoi(q + 9);
    for (k = 1; k < 3; k++) { if (g_want[k] < -1 || g_want[k] >= D_END) g_want[k] = D_AUTO; } if (g_want[1] == g_want[2]) g_want[1] = g_want[2] = D_AUTO;
    for (k = 1; k < 3; k++) { char key[12]; size_t i; sprintf_s(key, sizeof key, "player%d=", k); if ((q = strstr(t, key)) == 0) continue; q += 8; for (i = 0; i < 47 && q[i] && q[i] != '\r' && q[i] != '\n'; i++) g_lookname[k][i] = q[i]; g_lookname[k][i] = 0; }
    logf("options: language %s, flag %s, friendly fire %d, machine gun zoom %d, player 1 '%s', player 2 '%s'", g_lang ? "es" : "en", g_flagcode[0] ? g_flagcode : "us", g_ffire, g_mgzoom, g_lookname[1], g_lookname[2]);
}
static void looks_apply(void) { int p, k; char a[56]; looks_scan(); for (p = 1; p < 3; p++) { if (!g_lookname[p][0]) continue; for (k = 0; k < g_nlook; k++) { look_label(k, a, sizeof a); if (!strcmp(a, g_lookname[p])) { set_mesh(p, g_look[k].mesh); break; } } if (k == g_nlook) logf("look: '%s' of player %d is not in this level", g_lookname[p], p); } }
static void look_step(int p, int by) { int k; looks_scan(); k = look_now(p) + by; if (k < -1) k = g_nlook - 1; if (k >= g_nlook) k = -1; if (k < 0) { g_lookname[p][0] = 0; if (g_ownhero[p] == hero_of(p)) set_mesh(p, g_ownmesh[p]); } else { look_label(k, g_lookname[p], sizeof g_lookname[p]); set_mesh(p, g_look[k].mesh); } opt_save(); }
static void opt_texts(void) {
    int p, k; char a[56], t[80]; sprintf_s(t, sizeof t, L("FRIENDLY FIRE: %s", "FUEGO AMIGO: %s"), g_ffire ? L("ON", "S\303\215") : "NO"); b_text(by_path(g_bn[0]), t); sprintf_s(t, sizeof t, L("MACHINE GUN ZOOM: %s", "ZOOM EN AMETRALLADORA: %s"), g_mgzoom ? L("ON", "S\303\215") : "NO"); if (g_optpage) b_text(by_path(g_bn[3]), t);
    for (p = 1; p < 3; p++) { k = look_now(p); if (k < 0) strcpy_s(a, sizeof a, "CHRIS"); else look_label(k, a, sizeof a); sprintf_s(t, sizeof t, L("PLAYER %d: %s", "JUGADOR %d: %s"), p, a); b_text(by_path(g_bn[p]), t); }
}
static void opt_focus(DWORD b) { DWORD w = obj_of(gget("ZWINDOWSP1")); if (!w) w = obj_of(gget("StartupZWindows")); if (w && b) ((TC1)VF(w, 0x2ec))(w, 0, b); }
enum { NB_LEFT, NB_RIGHT, NB_UP, NB_DOWN };                             // which button an arrow leads to: ids at +0x78, +0x7c, +0x80, +0x84
static void nb_set(DWORD b, int dir, DWORD to) { *(DWORD *)(b + 0x78 + 4 * dir) = id_of(to); }
static void opt_entry(void) {                                        // the hidden button becomes the entry: second row, and no longer skipped by the arrows (+0x6c bit 2)
    DWORD q = by_path(g_bn[3]), o = by_path(g_bn[0]); if (!q || !o || !by_path(g_bn[1]) || !by_path(g_bn[2]) || !by_path(g_bn[4])) return;
    { DWORD bk = by_path(g_bn[4]); int i; for (i = 0; i < 3; i++) nb_set(by_path(g_bn[i]), NB_DOWN, q); nb_set(q, NB_UP, o); nb_set(q, NB_DOWN, bk); nb_set(q, NB_LEFT, q); nb_set(q, NB_RIGHT, q); nb_set(bk, NB_UP, q); nb_set(bk, NB_DOWN, o); }
    b_text(q, L("SPLIT SCREEN OPTIONS", "OPCIONES DE 2 JUGADORES")); w_pos(q, 0, 22); w_hide(q, 0); *(BYTE *)(q + 0x6c) &= (BYTE)~2; if (R(q + 0x70) == 0x20) *(DWORD *)(q + 0x70) = 0;
}
static void opt_leave(int focus) {
    int i, k; DWORD b[5]; if (!g_optpage) return; g_optpage = 0; for (i = 0; i < 5; i++) if (!(b[i] = by_path(g_bn[i]))) return;
    for (i = 0; i < 5; i++) { if (i < 4) b_text(b[i], g_optold[i].text); for (k = 0; k < 4; k++) *(DWORD *)(b[i] + 0x78 + 4 * k) = g_optold[i].nb[k]; if (i < 3) w_pos(b[i], g_optold[i].pos[0], g_optold[i].pos[1]); }
    w_text(by_path("Menu/Overlay/HeaderText"), g_opthead); opt_entry(); if (focus) opt_focus(b[3]); logf("options: page closed");
}
static void opt_enter(void) {
    static const int up[5] = {4, 0, 1, 2, 3}, down[5] = {1, 2, 3, 4, 0}; int i, k; DWORD b[5], q; for (i = 0; i < 5; i++) if (!(b[i] = by_path(g_bn[i]))) return;
    for (i = 0; i < 5; i++) { get_text(child_named(b[i], "Normal"), g_optold[i].text, 64); for (k = 0; k < 4; k++) g_optold[i].nb[k] = R(b[i] + 0x78 + 4 * k); q = R(b[i] + 8); if (q) rdmem(q + 0x24, g_optold[i].pos, 12); }
    get_text(by_path("Menu/Overlay/HeaderText"), g_opthead, sizeof g_opthead); logf("options: page opened");
    for (i = 0; i < 5; i++) { nb_set(b[i], NB_LEFT, b[i]); nb_set(b[i], NB_RIGHT, b[i]); nb_set(b[i], NB_UP, b[up[i]]); nb_set(b[i], NB_DOWN, b[down[i]]); }
    g_optpage = 1; looks_scan(); w_text(by_path("Menu/Overlay/HeaderText"), L("SPLIT SCREEN OPTIONS", "OPCIONES DE 2 JUGADORES")); opt_texts(); for (i = 0; i < 4; i++) w_pos(b[i], 0, 22.0f * i);
    opt_focus(b[0]); w_hide(b[3], 0); *(BYTE *)(b[3] + 0x6c) &= (BYTE)~2; opt_texts();
}
static void opt_change(int item, int by) { if (item == 0) { g_ffire = !g_ffire; opt_save(); } else if (item == 3) { g_mgzoom = !g_mgzoom; opt_save(); } else look_step(item, by); opt_texts(); logf("options: friendly fire %d, machine gun zoom %d, player 1 '%s', player 2 '%s'", g_ffire, g_mgzoom, g_lookname[1], g_lookname[2]); }
//START
static DWORD __fastcall hLinkCmd(DWORD m, DWORD edx, DWORD cmd) {
    DWORD pg = R(m + 0x44), b; char nm[32] = ""; int i; if (pg && R(pg + 4)) rdmem(R(pg + 4), nm, 31); nm[31] = 0;
    logf("menu: page '%s' command %lu state %lu, options page %d", nm, cmd, R(m + 0xdc), g_optpage);
    if (start_menu()) { DWORD slot = 99, to = 0, was, r; if (start_cmd(m, nm, cmd, &slot, &to)) return 0; if (slot > 5) return o_linkcmd(m, edx, cmd); was = R(m + 0x180 + 4 * slot); *(DWORD *)(m + 0x180 + 4 * slot) = to; r = o_linkcmd(m, edx, cmd); *(DWORD *)(m + 0x180 + 4 * slot) = was; return r; }
    if (strcmp(nm, "Menu") || R(m + 0xdc) != 2 || !hero_of(2)) return o_linkcmd(m, edx, cmd);
    if (!g_optpage) { b = by_path(g_bn[3]); if (b && b_focused(b) && cmd == R(b + 0x68)) { opt_enter(); return 0; } return o_linkcmd(m, edx, cmd); }
    for (i = 0; i < 4; i++) { b = by_path(g_bn[i]); if (b && b_focused(b) && cmd == R(b + 0x68)) { opt_change(i, 1); return 0; } }
    opt_leave(1); return 0;
}
static void options_tick(void) {
    static DWORD last; static int was[2]; DWORD n = GetTickCount(), pg; int i, k, now; if (n - last < 15) return; last = n;
    if (g_applyat && (int)(n - g_applyat) >= 0 && hero_of(1) && hero_of(2)) { g_applyat = 0; looks_apply(); }
    if (!hero_of(2)) { g_optpage = 0; return; } pg = by_path("Menu"); if (!pg || !shown(pg)) { if (g_optpage) opt_leave(0); return; }
    if (!g_optpage) { DWORD q = by_path(g_bn[3]); if (q && !shown(q)) opt_entry(); }
    for (k = 0; k < 2; k++) { now = key_down(k ? 0xCD : 0xCB, k ? VK_RIGHT : VK_LEFT); if (now && !was[k] && g_optpage) for (i = 0; i < 4; i++) if (b_focused(by_path(g_bn[i]))) { opt_change(i, k ? 1 : -1); break; } was[k] = now; }
}
static void w_cmd(const char *b) {      // tests: wt <path> <text> | wh <path> <0|1> | wp <path> <x> <y> | wi <path>
    static char keep[8][64]; static int k; char path[96] = "", rest[64] = ""; DWORD w; float x = 0, y = 0; sscanf_s(b + 2, "%95s %63[^\r\n]", path, (unsigned)sizeof path, rest, (unsigned)sizeof rest); w = by_path(path); if (!w) { logf("w: no '%s'", path); return; }
    if (b[1] == 't') { k = (k + 1) & 7; strcpy_s(keep[k], 64, rest); w_text(w, keep[k]); } else if (b[1] == 'h') w_hide(w, atoi(rest)); else if (b[1] == 'p') { sscanf_s(rest, "%f %f", &x, &y); w_pos(w, x, y); }
    { float p[3] = {0}; DWORD q = R(w + 8); if (q) rdmem(q + 0x24, p, 12); logf("w '%s' %08lx vt %08lx %s local %.1f %.1f %.1f, size %.0f x %.0f, in %.1f %.1f, cmd %lu flags %lx state %lx nb %lx %lx %lx %lx id %lx", path, w, R(w) - g_delta, shown(w) ? "shown" : "hidden", p[0], p[1], p[2], RF(w + 0x22), RF(w + 0x26), RF(w + 0x46), RF(w + 0x4a), R(w + 0x68), R(w + 0x6c), R(w + 0x70), R(w + 0x78), R(w + 0x7c), R(w + 0x80), R(w + 0x84), id_of(w)); }
}
static int movie_cmd(const char *b);
static int options_cmd(const char *b) {
    if (!strncmp(b, "entry", 5)) { g_entrymask = atoi(b + 5); logf("entry mask %d", g_entrymask); return 1; } if (!strncmp(b, "ctl", 3)) { int x = 0, y = 0, k = 2; sscanf_s(b + 3, "%d %d %d", &x, &y, &k); g_want[1] = x; g_want[2] = y; g_players = k; dev_scan(1); return 1; } if (!strncmp(b, "mapspot", 7)) { g_mapspot = atoi(b + 7); if (g_mapspot < 1 || g_mapspot > 2) g_mapspot = 2; return 1; } if (!strncmp(b, "pads", 4)) { g_fake = (unsigned)strtoul(b + 4, 0, 16) << 2; dev_scan(1); return 1; }
    if (b[0] == 'w' && strchr("thpi", b[1]) && b[2] == ' ') { w_cmd(b); return 1; }
    if (!strncmp(b, "hits", 4)) { g_hitlog = atoi(b + 4); logf("hit log %d", g_hitlog); } else if (!strncmp(b, "flag ", 5)) flag_cmd(b + 5); else if (!strncmp(b, "ffire", 5)) { g_ffire = atoi(b + 5) != 0; g_ffhits = 0; logf("friendly fire %d", g_ffire); } else if (!strncmp(b, "look", 4)) look_cmd(b + (b[4] == 's' ? 5 : 4));
    else if (!strncmp(b, "front", 5)) { int p = 0; float d = 200; sscanf_s(b + 5, "%d %f", &p, &d); front_cmd(p, d); } else if (!strncmp(b, "tree0", 5)) { static const char *const gn[] = {"ZWINDOWS", "ZWINDOWSP1", "StartupZWindows", "GameMenu", "MainCamera", "LevelController"}; char pa[96] = ""; DWORD o, r = R(DB() + 0xadc); int i; for (i = 0; i < 6; i++) logf("global %s = %08lx", gn[i], obj_of(gget(gn[i]))); g_wins = 0; logf("root %08lx", r); sscanf_s(b + 5, "%95s", pa, (unsigned)sizeof pa); o = by_path(pa); logf("path %s = %08lx", pa, o); if (o) tree_walk(o, 0, 1); }
    else if (!strncmp(b, "tree", 4)) { g_wins = 0; tree_walk(obj_of(gget("ZWINDOWSP1")), 0, 0); } else return movie_cmd(b); return 1;
}
static void patch_options(void) {
    static int done; void **slot = (void **)(VA_VT_ZFFHERO + 0x664); g_applyat = (GetTickCount() + 400) | 1; g_optpage = 0; if (done) return; done = 1;
    if (R((DWORD)slot) == 0x00593220u + g_delta) { swap_ptr(slot, hTakeHit, (void **)&o_takehit); logf("options: friendly fire switch ready"); } else logf("options: unexpected slot");
}

static void early_options(void) {          // from the first frame: the choices and the menu commands
    static int done; void **c = (void **)(0x006A768Cu + g_delta); if (done) return; done = 1; opt_load(); dev_scan(1);
    if (R((DWORD)c) == 0x0056A220u + g_delta) swap_ptr(c, hLinkCmd, (void **)&o_linkcmd); else logf("options: unexpected menu slot");
}
