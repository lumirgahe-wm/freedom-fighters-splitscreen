// ---- who plays with what (start menu page "SPLIT SCREEN"). No game access here: tested on its own by tools/assign_test.c ----
enum { D_NONE = -1, D_AUTO = 0, D_KB = 1, D_X1 = 2, D_U1 = 6, D_END = 8 };     // pads 2..5 = XInput 1..4, 6..7 = other USB pads
// have: bit d set = device d is connected. want: what the owner chose (D_AUTO = never chosen). out: what each player gets now.
static int first_pad(unsigned have, int not1, int not2) { int d; for (d = D_X1; d < D_END; d++) if ((have & (1u << d)) && d != not1 && d != not2) return d; return D_NONE; }
static void assign(unsigned have, int players, const int want[3], int out[3]) {
    int a = want[1], b = want[2]; have |= 1u << D_KB;
    if (players < 2) { out[1] = D_KB; out[2] = D_NONE; return; }      // single player: the plain game, which reads keyboard, mouse and its own pad itself
    if (a == D_AUTO && b == D_AUTO) {                                 // as before the menu: player 2 gets the second XInput pad, else the only pad; player 1 the rest
        int x = first_pad(have & 0x3c, 0, 0), y = x > 0 ? first_pad(have & 0x3c, x, 0) : D_NONE; out[1] = D_KB; out[2] = y > 0 ? y : x > 0 ? x : first_pad(have & 0xc0, 0, 0);
    } else {
        if (a == D_AUTO) a = b == D_KB ? first_pad(have, 0, 0) : D_KB; if (b == D_AUTO) b = a == D_KB ? first_pad(have, 0, 0) : D_KB;
        if (a == D_NONE || !(have & (1u << a))) a = b == D_KB ? first_pad(have, b, 0) : D_KB;            // a pad that is not there: another one, or the keyboard
        if (a == D_NONE) a = D_KB;
        if (b == D_NONE || !(have & (1u << b)) || b == a) { b = first_pad(have, a, 0); if (b == D_NONE && a != D_KB) b = D_KB; }
        out[1] = a; out[2] = b;
    }
}
// left/right on a player's row: the next connected device; the one the other player holds is swapped
static void choose(unsigned have, int players, int want[3], int p, int by) {
    int now[3] = {0}, d, i, q = 3 - p; assign(have, 2, want, now); have |= 1u << D_KB; d = now[p] < 0 ? D_KB : now[p];
    for (i = 0; i < D_END; i++) { d += by; if (d >= D_END) d = D_KB; if (d < D_KB) d = D_END - 1; if (have & (1u << d)) break; }
    if (players > 1 && d == now[q]) now[q] = now[p]; now[p] = d; if (now[q] == d) now[q] = D_NONE;
    want[1] = now[1]; want[2] = now[2];
}
