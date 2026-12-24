// ---- start menu: SINGLE PLAYER starts the plain game; SPLIT SCREEN opens the same NEW / LOAD page, then the controls page, then the difficulty or the load list ----
// The page is the game's own OptionsDemo (four buttons and BACK), which nothing in this version leads to. A menu's buttons 0..5 open the pages whose ids
// stand at menu+0x180; the main menu uses 0..3, the new button is 4.
#define START_PAGE "OptionsDemo"
#define ENTRY_CMD 4u
static const char *const g_sb[5] = {"OptionsDemo/Overlay/Buttons/Graphic", "OptionsDemo/Overlay/Buttons/Sound", "OptionsDemo/Overlay/Buttons/KeyboardSetup", "OptionsDemo/Overlay/Buttons/MouseSetup", "OptionsDemo/Overlay/PCBackButton"};
static const char g_nEntry[] = "SplitScreen"; static int g_starton, g_startpg;
static int start_menu(void) { return g_starton; }
static int start_page(void) { return g_startpg; }
#define SP_PAGE "SinglePlayerMenu"
static int g_split; static DWORD g_next;   // g_split: the NEW / LOAD page was opened from SPLIT SCREEN. g_next: the page that NEW or LOAD leads to, shown after the controls
static void start_mode(int split) { g_split = split; g_players = split ? 2 : 1; dev_scan(1); logf("start menu: %s", split ? "split screen, 2 players" : "single player"); }
static int start_change(int by);
static int start_cmd(DWORD m, const char *pg, DWORD cmd, DWORD *slot, DWORD *to) {     // 1 = used up; *slot = the link that must lead to *to during this command
    DWORD p; int i; if (R(m + 0xdc) != 2) return 0;
    if (!strcmp(pg, "GameMenu")) { if (cmd == 0) start_mode(0); else if (cmd == ENTRY_CMD && (p = by_path(SP_PAGE)) != 0) { start_mode(1); *slot = cmd; *to = id_of(p); } return 0; }
    if (!strcmp(pg, SP_PAGE) && cmd < 2) { if (!g_split) { if (g_players != 1) start_mode(0); return 0; } g_next = R(m + 0x180 + 4 * cmd); p = by_path(START_PAGE); if (p && g_next) { *slot = cmd; *to = id_of(p); } return 0; }
    if (strcmp(pg, START_PAGE) || cmd >= 6) return 0; i = start_change(1); if (!i && b_focused(by_path(g_sb[3])) && g_next) { *slot = cmd; *to = g_next; } return i;
}
static void dev_label(int p, char *out, size_t n) {
    int d = g_dev[p], w = g_want[p]; char a[40];
    if (d == D_KB) strcpy_s(a, sizeof a, L("KEYBOARD AND MOUSE", "TECLADO Y RAT\303\223N")); else if (d == D_NONE) strcpy_s(a, sizeof a, L("CONNECT A PAD", "CONECTA UN MANDO"));
    else if (d < D_U1) sprintf_s(a, sizeof a, L("PAD %d", "MANDO %d"), d - D_X1 + 1); else sprintf_s(a, sizeof a, L("USB PAD %d", "MANDO USB %d"), d - D_U1 + 1);
    (void)w; sprintf_s(out, n, L("PLAYER %d: %s", "JUGADOR %d: %s"), p, a);
}
static void start_texts(void) {            // only what changed: the text widgets copy it
    static char shown_[4][64]; static DWORD of; char t[4][64]; int i; DWORD b = by_path(g_sb[0]); if (b != of) { of = b; memset(shown_, 0, sizeof shown_); }
    dev_label(1, t[0], 64); dev_label(2, t[1], 64); strcpy_s(t[2], 64, L("LANGUAGE: ENGLISH", "IDIOMA: ESPA\303\221OL")); strcpy_s(t[3], 64, L("CONTINUE", "CONTINUAR"));
    for (i = 0; i < 4; i++) if (strcmp(t[i], shown_[i])) { strcpy_s(shown_[i], 64, t[i]); b_text(by_path(g_sb[i]), t[i]); logf("start menu: %s", t[i]); }
}
static int start_change(int by) {          // the focused row; 0 = CONTINUE or BACK
    int i; for (i = 0; i < 3 && !b_focused(by_path(g_sb[i])); i++) {} if (i == 3) return 0;
    if (i == 2) { g_lang = !g_lang; logf("language: %s", g_lang ? "es" : "en"); w_text(by_path(START_PAGE "/Overlay/HeaderText"), L("SPLIT SCREEN", "2 JUGADORES")); opt_save(); } else choose(g_have, 2, g_want, i + 1, by);
    opt_save(); dev_scan(1); start_texts(); return 1;
}
static DWORD g_entrysrc, g_entrynew; static int g_entrymask = -1;        // tests: 1 init, 2 text, 4 place; 0 = wait for a command
static void w_state(const char *tag, DWORD w) { DWORD p = w ? R(w + 8) : 0; if (w) logf("%s %08lx: +1c %lx +2a %lx +2e %lx +32 %lx +36 %lx +3a %lx mesh %lx flags %lx +90 %lx text %lx font %lx", tag, w, R(w + 0x1c), R(w + 0x2a), R(w + 0x2e), R(w + 0x32), R(w + 0x36), R(w + 0x3a), p ? R(p + 0x6c) : 0, p ? R(p + 0x3c) : 0, R(w + 0x90), R(w + 0x97), R(w + 0x9f)); }
static void text_like(DWORD to, DWORD from) {     // a copied text has no font, size or spacing: the engine leaves them out, and drawing it then crashes
    char t[64]; if (!to || !from || R(to + 0x9f)) return; memcpy((void *)(to + 0x93), (void *)(from + 0x93), 4); memcpy((void *)(to + 0x9f), (void *)(from + 0x9f), 8); get_text(from, t, sizeof t); w_text(to, t);
}
static void do_entry(void) { DWORD s = g_entrysrc; static const char *const part[2] = {"Normal", "Focus"}; int i; g_entrynew = ((TC5)VF(s, 0x1b8))(s, 0, parent_of(s), 0, (DWORD)g_nEntry, 0, 1); if (g_entrynew) for (i = 0; i < 2; i++) text_like(child_named(g_entrynew, part[i]), child_named(s, part[i])); if (g_entrynew && (g_entrymask & 1)) ((TC0)VF(g_entrynew, 0x1c8))(g_entrynew, 0); }
static void entry_place(void) {            // the game puts its own four back in their old places every time the page opens
    static const char *const nm[5] = {"SinglePlayer", g_nEntry, "Options", "QuitGame", "Credits"}; static const float x[5] = {0, 137, 262, 346, 448}; DWORD b[5], q, box = by_path("GameMenu/Overlay/Buttons"); int i; float p[3];
    for (i = 0; i < 5; i++) if (!(b[i] = child_named(box, nm[i]))) return;
    for (i = 0; i < 5; i++) { q = R(b[i] + 8); p[0] = -1; if (q) rdmem(q + 0x24, p, 12); if (fabs(p[0] - x[i]) > 0.5) w_pos(b[i], x[i], 0); nb_set(b[i], NB_LEFT, b[(i + 4) % 5]); nb_set(b[i], NB_RIGHT, b[(i + 1) % 5]); }
}
static void start_entry(void) {            // a fifth button, copied from CREDITS, second in the row
    static const char *const nm[5] = {"SinglePlayer", g_nEntry, "Options", "QuitGame", "Credits"}; DWORD b[5], box = by_path("GameMenu/Overlay/Buttons"); int i; static DWORD failed;
    if (g_entrymask < 0) g_entrymask = 7; if (!g_entrymask || !box || failed == box || !by_path(START_PAGE)) return; if (child_named(box, g_nEntry)) { if (g_entrymask & 4) entry_place(); return; } g_entrysrc = child_named(box, "Credits"); if (!g_entrysrc) return;
    g_step = "start menu entry"; with_refs_unlocked(do_entry); g_step = "idle"; if (!g_entrynew) { failed = box; logf("start menu: no copy of the button"); return; }
    for (i = 0; i < 5; i++) if (!(b[i] = child_named(box, nm[i]))) { failed = box; logf("start menu: button '%s' missing", nm[i]); return; }
    *(DWORD *)(b[1] + 0x68) = ENTRY_CMD; if (deaf()) { w_state("old normal", child_named(b[4], "Normal")); w_state("new normal", child_named(b[1], "Normal")); w_state("old focus", child_named(b[4], "Focus")); w_state("new focus", child_named(b[1], "Focus")); }
    if (g_entrymask & 2) b_text(b[1], L("SPLIT SCREEN", "2 JUGADORES")); if (deaf()) { w_state("new normal", child_named(b[1], "Normal")); w_state("new focus", child_named(b[1], "Focus")); } if (!(g_entrymask & 4)) return;
    entry_place(); logf("start menu: split screen entry added (%08lx)", b[1]);
}
static void start_tick(void) {
    static DWORD last; static int was[2]; DWORD n = GetTickCount(), pg, b[5]; int i, k, now; if (n - last < 15) return; last = n;
    if (!R(VA_G_ENGINE) || !DB() || !R(DB() + 0xadc)) return;      // the first frames: no scene yet
    g_starton = !hero_of(1) && obj_of(gget("StartupZWindows")) != 0; if (!g_starton) { g_startpg = 0; return; }
    if (shown(by_path("GameMenu"))) start_entry();
    { static char old[64]; static DWORD of; static int is, il = -1; DWORD h = by_path(SP_PAGE "/Overlay/HeaderText"); if (h && h != of) { of = h; is = 0; get_text(h, old, sizeof old); } if (h && (is != g_split || (is && il != g_lang))) { is = g_split; il = g_lang; w_text(h, is ? L("SPLIT SCREEN", "2 JUGADORES") : old); } }
    pg = by_path(START_PAGE); if (!pg || !shown(pg)) { if (g_startpg) logf("start menu: page closed"); g_startpg = 0; return; }
    for (i = 0; i < 5; i++) if (!(b[i] = by_path(g_sb[i]))) return;
    if (!g_startpg) {
        g_startpg = 1; dev_scan(1); w_text(by_path(START_PAGE "/Overlay/HeaderText"), L("SPLIT SCREEN", "2 JUGADORES"));
        for (i = 0; i < 5; i++) { if (i < 4) w_pos(b[i], 0, 22.0f * i); nb_set(b[i], NB_LEFT, b[i]); nb_set(b[i], NB_RIGHT, b[i]); nb_set(b[i], NB_UP, b[(i + 4) % 5]); nb_set(b[i], NB_DOWN, b[(i + 1) % 5]); }     // row 2: the language (friendly fire is only in the pause menu, owner 2026-12-23)
        opt_focus(b[0]);
    }
    dev_scan(0); start_texts();
    for (k = 0; k < 2; k++) { now = key_down(k ? 0xCD : 0xCB, k ? VK_RIGHT : VK_LEFT); if (now && !was[k]) start_change(k ? 1 : -1); was[k] = now; }
}
