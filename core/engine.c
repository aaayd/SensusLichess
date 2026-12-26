/* engine.c - a small chess program: alpha-beta search with quiescence, null move, killers and history, going one move deeper at a
 * time until its time is over. What it needs for each depth comes from the heap: a thread's stack on the unit may be small. */
#include "engine.h"
#include "platform/platform.h"

#define PLY_MAX 48
#define MATE 30000
#define INF 32000

typedef struct { chess_pos p; chess_move m[CHESS_MOVES_MAX], killer[2]; int s[CHESS_MOVES_MAX]; } ply;
static ply *S;
static int (*g_hist)[64];                             /* [from] [to] */
static int (*g_stop)(void);
static u32 g_nodes, g_t0, g_ms, g_rest, g_rand;
static int g_halt;

/* looks up to seven moves ahead at most, that many ms, and is off by up to that many hundredths of a pawn */
static const struct { int depth, ms, noise; } LEVEL[8] = { {1, 500, 260}, {1, 500, 120}, {2, 700, 90}, {2, 700, 35}, {3, 1200, 20}, {4, 1500, 10}, {6, 2000, 0}, {30, 4000, 0} };

static const short VALUE[6] = { 100, 320, 330, 500, 950, 0 };
/* what a square is worth, for white, a8 first: pawn, knight, bishop, rook, queen, king; the king at the end of the game */
static const signed char SQUARE[7][64] = {
  { 0,0,0,0,0,0,0,0, 60,60,60,60,60,60,60,60, 22,24,28,34,34,28,24,22, 8,10,14,28,28,14,10,8, 0,2,6,24,24,4,2,0, 4,2,0,6,6,-6,2,4, 4,8,6,-18,-18,10,10,4, 0,0,0,0,0,0,0,0 },
  { -50,-35,-28,-26,-26,-28,-35,-50, -35,-15,2,4,4,2,-15,-35, -26,4,14,18,18,14,4,-26, -24,6,18,24,24,18,6,-24, -26,2,16,22,22,16,2,-26, -28,4,12,14,14,12,4,-28, -36,-18,0,5,5,0,-18,-36, -50,-34,-28,-26,-26,-28,-34,-50 },
  { -18,-10,-10,-10,-10,-10,-10,-18, -8,2,0,0,0,0,2,-8, -8,4,8,10,10,8,4,-8, -6,8,8,14,14,8,8,-6, -6,4,12,14,14,12,4,-6, -6,10,10,8,8,10,10,-6, -8,12,4,4,4,4,12,-8, -18,-8,-12,-8,-8,-12,-8,-18 },
  { 4,4,4,6,6,4,4,4, 16,18,18,18,18,18,18,16, -2,2,2,4,4,2,2,-2, -4,0,2,4,4,2,0,-4, -6,0,0,2,2,0,0,-6, -6,0,0,2,2,0,0,-6, -8,-2,0,2,2,0,-2,-8, -4,-2,6,10,10,8,-2,-4 },
  { -14,-6,-4,0,0,-4,-6,-14, -8,-4,2,2,2,2,-4,-8, -4,2,6,6,6,6,2,-4, -2,2,6,8,8,6,2,-2, -2,2,6,8,8,6,2,-2, -4,4,4,4,4,4,2,-4, -8,0,4,2,2,0,0,-8, -14,-8,-6,2,-2,-8,-8,-14 },
  { -50,-50,-50,-50,-50,-50,-50,-50, -50,-50,-50,-50,-50,-50,-50,-50, -45,-45,-45,-50,-50,-45,-45,-45, -40,-40,-45,-50,-50,-45,-40,-40, -30,-35,-40,-45,-45,-40,-35,-30, -15,-22,-28,-34,-34,-28,-22,-15, 14,10,-8,-20,-20,-10,12,14, 18,30,14,-6,0,-4,34,20 },
  { -50,-34,-24,-18,-18,-24,-34,-50, -26,-8,0,4,4,0,-8,-26, -18,4,18,24,24,18,4,-18, -16,6,24,32,32,24,6,-16, -18,2,22,30,30,22,2,-18, -20,-2,12,18,18,12,-2,-20, -28,-12,0,4,4,0,-12,-28, -50,-34,-24,-20,-20,-24,-34,-50 } };

static int kind(char c) { switch (c | 32) { case 'p': return 0; case 'n': return 1; case 'b': return 2; case 'r': return 3; case 'q': return 4; default: return 5; } }

/* how good the position is for the side to move, in hundredths of a pawn */
static int judge(const chess_pos *p)
{
  int s, v[2] = { 0, 0 }, heavy = 0, bishops[2] = { 0, 0 }, k[2] = { 0, 0 }, c;
  u8 pawns[2][10] = { { 0 } };                        /* on each file, with an empty one at each side */
  for (s = 0; s < 64; s++) if ((p->b[s] | 32) == 'p') pawns[p->b[s] >= 'a'][(s & 7) + 1]++;
  for (s = 0; s < 64; s++) {
    int t, f = (s & 7) + 1;
    char x = p->b[s];
    if (!x) continue;
    c = x >= 'a'; t = kind(x);
    if (t == 5) { k[c] = c ? s : s ^ 56; continue; }
    v[c] += VALUE[t] + SQUARE[t][c ? s : s ^ 56];
    if (t) heavy += t < 3 ? 1 : t == 3 ? 2 : 4;
    if (t == 2) bishops[c]++;
    if (t == 3 && !pawns[c][f]) v[c] += pawns[!c][f] ? 10 : 20;
    if (!t) {
      if (pawns[c][f] > 1) v[c] -= 8;
      if (!pawns[c][f - 1] && !pawns[c][f + 1]) v[c] -= 12;
      if (!pawns[!c][f - 1] && !pawns[!c][f] && !pawns[!c][f + 1]) { int r = c ? 7 - (s >> 3) : s >> 3; v[c] += 6 * r + r * r * (heavy < 9 ? 2 : 1); }
    }
  }
  if (heavy > 24) heavy = 24;
  for (c = 0; c < 2; c++) {
    v[c] += (SQUARE[5][k[c]] * heavy + SQUARE[6][k[c]] * (24 - heavy)) / 24;
    if (bishops[c] > 1) v[c] += 30;
  }
  if (heavy < 9 && (v[0] - v[1] > 300 || v[1] - v[0] > 300)) {      /* winning: drive the other king to the edge, bring one's own */
    int w = v[1] > v[0], a = k[!w], b = k[w] ^ 56, f = a & 7, r = a >> 3, d;
    v[w] += 8 * ((f < 4 ? 3 - f : f - 4) + (r < 4 ? 3 - r : r - 4));
    d = ((a & 7) > (b & 7) ? (a & 7) - (b & 7) : (b & 7) - (a & 7)) + ((a >> 3) > (b >> 3) ? (a >> 3) - (b >> 3) : (b >> 3) - (a >> 3));
    v[w] += 4 * (14 - d);
  }
  return (p->black ? v[1] - v[0] : v[0] - v[1]) + 8;
}

static int over(void)
{
  if (!g_halt && !(++g_nodes & 255)) {
    u32 now = pl_ticks();
    if (now - g_t0 >= g_ms || g_stop()) g_halt = 1;
    else if (now - g_rest >= 25) { pl_sleep(1); g_rest = pl_ticks(); }      /* the screen shall stay smooth */
  }
  return g_halt;
}

static void rate(ply *y, int n, chess_move first)
{
  int i;
  for (i = 0; i < n; i++) {
    chess_move m = y->m[i];
    char x = y->p.b[MV_TO(m)];
    y->s[i] = m == first ? 1 << 30 : x ? (1 << 20) + VALUE[kind(x)] * 16 - VALUE[kind(y->p.b[MV_FROM(m)])] : MV_PROMO(m) == 4 ? (1 << 20) + 9000
      : m == y->killer[0] ? 1 << 19 : m == y->killer[1] ? (1 << 19) - 1 : g_hist[MV_FROM(m)][MV_TO(m)];
  }
}

static chess_move best_next(ply *y, int i, int n)
{
  int j, b = i, t;
  chess_move m;
  for (j = i + 1; j < n; j++) if (y->s[j] > y->s[b]) b = j;
  m = y->m[b]; y->m[b] = y->m[i]; y->m[i] = m;
  t = y->s[b]; y->s[b] = y->s[i]; y->s[i] = t;
  return m;
}

/* only what takes something, until the position is quiet */
static int quiet(int d, int a, int b)
{
  ply *y = &S[d];
  int i, n, v = judge(&y->p);
  if (over() || d >= PLY_MAX - 1 || v >= b) return v;
  if (v > a) a = v;
  n = chess_rough(&y->p, y->m, 1);
  rate(y, n, 0);
  for (i = 0; i < n; i++) {
    chess_move m = best_next(y, i, n);
    char x = y->p.b[MV_TO(m)];
    if (v + (x ? VALUE[kind(x)] : 100) + (MV_PROMO(m) ? 850 : 0) + 150 < a) continue;
    S[d + 1].p = y->p; chess_make(&S[d + 1].p, m);
    if (chess_exposed(&S[d + 1].p)) continue;
    { int w = -quiet(d + 1, -b, -a); if (g_halt) return a; if (w >= b) return w; if (w > a) a = w; }
  }
  return a;
}

static int pieces(const chess_pos *p) { int s, n = 0; for (s = 0; s < 64; s++) if (p->b[s] && (p->b[s] >= 'a') == p->black && kind(p->b[s]) % 5) n++; return n; }

static int search(int d, int depth, int a, int b, int null)
{
  ply *y = &S[d];
  int i, n, v, done = 0, check;
  if (over()) return 0;
  check = chess_check(&y->p) >= 0;
  if (check) depth++;
  if (depth <= 0 || d >= PLY_MAX - 2) return quiet(d, a, b);
  if (null && !check && depth >= 3 && b < MATE - 100 && pieces(&y->p) > 1) {
    S[d + 1].p = y->p; S[d + 1].p.black = !y->p.black; S[d + 1].p.ep = -1;
    v = -search(d + 1, depth - 3, -b, -b + 1, 0);
    if (g_halt) return 0;
    if (v >= b) return b;
  }
  n = chess_rough(&y->p, y->m, 0);
  rate(y, n, 0);
  for (i = 0; i < n; i++) {
    chess_move m = best_next(y, i, n);
    int calm = !y->p.b[MV_TO(m)] && !MV_PROMO(m), less;
    S[d + 1].p = y->p; chess_make(&S[d + 1].p, m);
    if (chess_exposed(&S[d + 1].p)) continue;
    less = calm && !check && depth >= 3 && done >= 4 ? 1 : 0;
    if (!done) v = -search(d + 1, depth - 1, -b, -a, 1);
    else {
      v = -search(d + 1, depth - 1 - less, -a - 1, -a, 1);
      if (v > a && (less || v < b)) v = -search(d + 1, depth - 1, -b, -a, 1);
    }
    if (g_halt) return 0;
    done++;
    if (v > a) a = v;
    if (a >= b) {
      if (calm) { if (y->killer[0] != m) { y->killer[1] = y->killer[0]; y->killer[0] = m; } if ((g_hist[MV_FROM(m)][MV_TO(m)] += depth * depth) > 1 << 18) g_hist[MV_FROM(m)][MV_TO(m)] = 1 << 17; }
      return a;
    }
  }
  return done ? a : check ? -MATE + d : 0;
}

static int same(const chess_pos *a, const chess_pos *b) { int i; if (a->black != b->black || a->castle != b->castle) return 0; for (i = 0; i < 64; i++) if (a->b[i] != b->b[i]) return 0; return 1; }

u32 engine_nodes(void) { return g_nodes; }

chess_move engine_move(const chess_pos *p, int level, const chess_pos *past, u32 npast, int (*stopped)(void))
{
  chess_move all[CHESS_MOVES_MAX], best = 0;
  int value[CHESS_MOVES_MAX], off[CHESS_MOVES_MAX], seen[CHESS_MOVES_MAX], n = chess_legal(p, all), i, j, depth, noise;
  u32 k;
  if (!n) return 0;
  if (level < 1) level = 1;
  if (level > 8) level = 8;
  noise = LEVEL[level - 1].noise;
  S = pl_alloc(PLY_MAX * sizeof *S); g_hist = pl_alloc(64 * sizeof *g_hist);
  if (!S || !g_hist) { pl_free(S); pl_free(g_hist); return all[0]; }
  g_stop = stopped; g_nodes = 0; g_halt = 0; g_t0 = g_rest = pl_ticks(); g_ms = (u32)LEVEL[level - 1].ms;
  pl_random((u8 *)&g_rand, sizeof g_rand);
  for (i = 0; i < n; i++) {
    chess_pos q = *p;
    chess_make(&q, all[i]);
    g_rand = g_rand * 1103515245u + 12345u;
    off[i] = (int)((g_rand >> 12) % (u32)(2 * noise + 7)) - noise - 3;      /* also the best levels do not play the same game twice */
    value[i] = 0;
    for (seen[i] = 0, k = 0; k < npast; k++) seen[i] += same(&past[k], &q);
  }
  best = all[0];
  for (depth = 1; depth <= LEVEL[level - 1].depth && !g_halt; depth++) {
    int a = -INF, at = -1;
    for (i = 0; i < n; i++) {
      int v, low = noise ? -INF : a - 8 > -INF ? a - 8 : -INF;               /* a noisy level has to know each move's value */
      S[1].p = *p; chess_make(&S[1].p, all[i]);
      v = seen[i] >= 2 ? 0 : -search(1, depth - 1, -INF, -low, 1);
      if (g_halt) break;
      if (seen[i] == 1) v = v > 0 ? v / 2 : v;
      value[i] = v;
      if (v < MATE - 200 && v > -MATE + 200) v += off[i];
      if (v > a) { a = v; at = i; }
    }
    if (at >= 0 && (!g_halt || at == 0 || a > value[0])) best = all[at];
    for (i = at; i > 0; i--) {                         /* the best comes first the next time, also when the time ends in the middle */
      chess_move m = all[i]; all[i] = all[i - 1]; all[i - 1] = m;
      j = value[i]; value[i] = value[i - 1]; value[i - 1] = j;
      j = off[i]; off[i] = off[i - 1]; off[i - 1] = j; j = seen[i]; seen[i] = seen[i - 1]; seen[i - 1] = j;
    }
    if (a > MATE - 200 || n == 1) break;
  }
  pl_free(S); pl_free(g_hist); S = 0; g_hist = 0;
  return best;
}
