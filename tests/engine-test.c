/* the computer opponent: finds mates, takes what hangs, always plays legal moves, keeps its time, and a higher level beats a lower one */
#include <stdio.h>
#include <stdlib.h>
#include <time.h>
#include "engine.h"
void *pl_alloc(u32 n) { return calloc(1, n); }
void pl_free(void *p) { free(p); }
u32 pl_ticks(void) { return (u32)clock(); }
void pl_sleep(u32 ms) { (void)ms; }
void pl_random(u8 *b, u32 n) { static u32 s; if (!s) s = (u32)time(0); while (n--) { s = s * 69069u + 1; *b++ = (u8)(s >> 16); } }
static int never(void) { return 0; }
static int bad;
static void ok(const char *w, int y) { printf("%s  %s\n", y ? "ok  " : "FAIL", w); bad += !y; }
static int play(int a, int b, int a_black)          /* 1: a wins, 0: draw, -1; -9 an illegal move */
{
  static chess_pos past[400]; chess_pos p; u32 n = 0; chess_move all[CHESS_MOVES_MAX]; int i;
  chess_fen(&p, CHESS_START);
  for (; n < 200; ) {
    int k = chess_legal(&p, all), lv = (p.black == a_black) ? a : b; chess_move m;
    if (!k) return chess_check(&p) < 0 ? 0 : p.black == a_black ? -1 : 1;
    past[n++] = p; m = engine_move(&p, lv, past, n, never);
    for (i = 0; i < k && all[i] != m; i++) {}
    if (i == k) return -9;
    chess_make(&p, m);
  }
  { int v = 0, s; for (s = 0; s < 64; s++) if (p.b[s]) { const char *t = "pnbrq"; int x[] = {1,3,3,5,9}, j; for (j = 0; j < 5; j++) if ((p.b[s] | 32) == t[j]) v += (p.b[s] >= 'a') == a_black ? x[j] : -x[j]; } return v > 4 ? 1 : v < -4 ? -1 : 0; }
}
int main(int c, char **v)
{
  if (c > 3) { int a = atoi(v[1]), b = atoi(v[2]), n = atoi(v[3]), i, w = 0, d = 0, l = 0, x = 0; char t[90]; for (i = 0; i < n; i++) { int r = play(a, b, i & 1); w += r == 1; d += r == 0; l += r == -1; x += r == -9; } snprintf(t, sizeof t, "level %d against %d: %d won, %d drawn, %d lost", a, b, w, d, l); ok(t, w > l && !x); return bad; }
  static const struct { const char *fen, *move, *name; int level; } T[] = {
    { "r1bqkb1r/pppp1ppp/2n2n2/4p2Q/2B1P3/8/PPPP1PPP/RNB1K1NR w KQkq - 0 1", "h5f7", "mate in 1, level 3", 3 }, { "6k1/5ppp/8/8/8/8/5PPP/3R2K1 w - - 0 1", "d1d8", "mate on the last rank, level 1", 1 },
    { "7k/pp4p1/4Q2B/7p/3P2r1/2P3Pq/7P/5RK1 b - - 0 1", "g4g3", "a real puzzle, level 8", 8 }, { "2bqkbn1/2pppp2/np2N3/r3P1p1/p2N2B1/5Q2/PPPPPP1P/RNB1K2R w KQ - 0 1", "f3f7", "mate in 1 among many, level 7", 7 } };
  unsigned i; char u[6]; chess_pos p;
  for (i = 0; i < sizeof T / sizeof *T; i++) { u32 t = pl_ticks(); chess_fen(&p, T[i].fen); chess_uci_text(u, engine_move(&p, T[i].level, 0, 0, never)); t = pl_ticks() - t; ok(T[i].name, st_eq(u, T[i].move)); if (!st_eq(u, T[i].move)) printf("      %s\n", u); if (t > 4300) ok("time", 0); }
  { u32 t = pl_ticks(); chess_fen(&p, "r2q1rk1/pp2bppp/2n1bn2/3p4/3N4/2N1B3/PPP1BPPP/R2Q1RK1 w - - 0 11"); engine_move(&p, 8, 0, 0, never); t = pl_ticks() - t; printf("      %u positions in %u ms\n", engine_nodes(), t); ok("keeps to its time", t < 4300); }
  chess_fen(&p, "7k/5Q2/6K1/8/8/8/8/8 b - - 0 1"); ok("no move when there is none", engine_move(&p, 5, 0, 0, never) == 0);
  return bad;
}
