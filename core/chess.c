#include "chess.h"

static int is_white(char c) { return c >= 'A' && c <= 'Z'; }
static int mine(const chess_pos *p, char c) { return c && is_white(c) == !p->black; }
static char kind(char c) { return c >= 'a' ? (char)(c - 32) : c; }

static const signed char KNIGHT[8][2] = {{1,2},{2,1},{2,-1},{1,-2},{-1,-2},{-2,-1},{-2,1},{-1,2}};
static const signed char AROUND[8][2] = {{1,0},{-1,0},{0,1},{0,-1},{1,1},{1,-1},{-1,1},{-1,-1}};      /* straight ones first */

static int at(int f, int r) { return f >= 0 && f < 8 && r >= 0 && r < 8 ? r * 8 + f : -1; }

/* is the square attacked by that side */
static int attacked(const chess_pos *p, int sq, int by_black)
{
  int f = sq & 7, r = sq >> 3, i, s;
#define IS(s, k) (p->b[s] == (by_black ? (k) + 32 : (k)))
  for (i = -1; i <= 1; i += 2) if ((s = at(f + i, by_black ? r + 1 : r - 1)) >= 0 && IS(s, 'P')) return 1;
  for (i = 0; i < 8; i++) if ((s = at(f + KNIGHT[i][0], r + KNIGHT[i][1])) >= 0 && IS(s, 'N')) return 1;
  for (i = 0; i < 8; i++) {
    int n, x = f, y = r;
    for (n = 1; (s = at(x += AROUND[i][0], y += AROUND[i][1])) >= 0; n++) {
      if (!p->b[s]) continue;
      if (IS(s, 'Q') || IS(s, i < 4 ? 'R' : 'B') || (n == 1 && IS(s, 'K'))) return 1;
      break;
    }
  }
#undef IS
  return 0;
}

static int king(const chess_pos *p, int black)
{
  int s;
  for (s = 0; s < 64; s++) if (p->b[s] == (black ? 'k' : 'K')) return s;
  return -1;
}

int chess_check(const chess_pos *p)
{
  int k = king(p, p->black);
  return k >= 0 && attacked(p, k, !p->black) ? k : -1;
}

void chess_make(chess_pos *p, chess_move m)
{
  int from = MV_FROM(m), to = MV_TO(m), step;
  char c = p->b[from], k = kind(c);
  if (k == 'P' && to == p->ep && !p->b[to] && ((from ^ to) & 7)) p->b[to + (p->black ? 8 : -8)] = 0;
  if (k == 'K' && (step = to - from, step == 2 || step == -2)) {
    int rook = step > 0 ? from + 3 : from - 4, mid = from + step / 2;
    p->b[mid] = p->b[rook]; p->b[rook] = 0;
  }
  p->ep = -1;
  if (k == 'P' && (to - from == 16 || from - to == 16)) p->ep = (signed char)((from + to) / 2);
  if (MV_PROMO(m)) c = (char)("NBRQ"[MV_PROMO(m) - 1] + (p->black ? 32 : 0));
  p->b[from] = 0; p->b[to] = c;
#define LOST(sq, bits) if (from == (sq) || to == (sq)) p->castle &= (u8)~(bits)
  LOST(4, 3); LOST(60, 12); LOST(7, 1); LOST(0, 2); LOST(63, 4); LOST(56, 8);
#undef LOST
  p->black = !p->black;
}

/* how: 0 legal moves, 1 all that the pieces can do, 2 of those only the ones that take or promote */
static int add(const chess_pos *p, chess_move *out, int n, int from, int to, int promo, int how)
{
  chess_pos q = *p;
  chess_move m = (chess_move)(from | to << 6 | promo << 12);
  int k;
  if (n >= CHESS_MOVES_MAX) return n;
  if (how == 2 && !p->b[to] && promo != 4 && to != p->ep) return n;
  if (how) { out[n] = m; return n + 1; }
  chess_make(&q, m);
  k = king(&q, p->black);
  if (k < 0 || attacked(&q, k, !p->black)) return n;
  out[n] = m;
  return n + 1;
}

static int add_pawn(const chess_pos *p, chess_move *out, int n, int from, int to, int how)
{
  int i, r = to >> 3;
  if (r != 0 && r != 7) return add(p, out, n, from, to, 0, how);
  for (i = 4; i; i--) n = add(p, out, n, from, to, i, how);
  return n;
}

static int generate(const chess_pos *p, chess_move *out, int how)
{
  int n = 0, from, i, s;
  for (from = 0; from < 64; from++) {
    char c = p->b[from], k = kind(c);
    int f = from & 7, r = from >> 3;
    if (!mine(p, c)) continue;
    if (k == 'P') {
      int up = p->black ? -1 : 1;
      if ((s = at(f, r + up)) >= 0 && !p->b[s]) {
        n = add_pawn(p, out, n, from, s, how);
        if (r == (p->black ? 6 : 1) && !p->b[s + 8 * up]) n = add(p, out, n, from, s + 8 * up, 0, how);
      }
      for (i = -1; i <= 1; i += 2)
        if ((s = at(f + i, r + up)) >= 0 && (p->b[s] ? !mine(p, p->b[s]) : s == p->ep)) n = add_pawn(p, out, n, from, s, how);
    } else if (k == 'N') {
      for (i = 0; i < 8; i++) if ((s = at(f + KNIGHT[i][0], r + KNIGHT[i][1])) >= 0 && !mine(p, p->b[s])) n = add(p, out, n, from, s, 0, how);
    } else {
      for (i = k == 'B' ? 4 : 0; i < (k == 'R' ? 4 : 8); i++) {
        int x = f, y = r;
        while ((s = at(x += AROUND[i][0], y += AROUND[i][1])) >= 0) {
          if (!mine(p, p->b[s])) n = add(p, out, n, from, s, 0, how);
          if (p->b[s] || k == 'K') break;
        }
      }
      if (k == 'K' && from == (p->black ? 60 : 4) && !attacked(p, from, !p->black)) {
        int bits = p->black ? p->castle >> 2 : p->castle;
        char rook = p->black ? 'r' : 'R';
        if ((bits & 1) && !p->b[from + 1] && !p->b[from + 2] && p->b[from + 3] == rook && !attacked(p, from + 1, !p->black)) n = add(p, out, n, from, from + 2, 0, how);
        if ((bits & 2) && !p->b[from - 1] && !p->b[from - 2] && !p->b[from - 3] && p->b[from - 4] == rook && !attacked(p, from - 1, !p->black)) n = add(p, out, n, from, from - 2, 0, how);
      }
    }
  }
  return n;
}

int chess_legal(const chess_pos *p, chess_move *out) { return generate(p, out, 0); }
int chess_rough(const chess_pos *p, chess_move *out, int takes) { return generate(p, out, takes ? 2 : 1); }
int chess_exposed(const chess_pos *p) { int k = king(p, !p->black); return k < 0 || attacked(p, k, p->black); }

int chess_fen(chess_pos *p, const char *s)
{
  int f = 0, r = 7;
  memset(p, 0, sizeof *p);
  p->ep = -1;
  for (; *s && *s != ' '; s++) {
    if (*s == '/') { if (f != 8 || --r < 0) return 0; f = 0; }
    else if (*s >= '1' && *s <= '8') { f += *s - '0'; if (f > 8) return 0; }
    else {
      const char *k = "PNBRQKpnbrqk";
      while (*k && *k != *s) k++;
      if (!*k || f > 7) return 0;
      p->b[r * 8 + f++] = *s;
    }
  }
  if (r != 0 || f != 8) return 0;
  if (*s) s++;
  if (*s) { p->black = *s == 'b'; s++; }
  if (*s == ' ') s++;
  for (; *s && *s != ' '; s++) p->castle |= *s == 'K' ? 1 : *s == 'Q' ? 2 : *s == 'k' ? 4 : *s == 'q' ? 8 : 0;
  if (*s == ' ') s++;
  if (s[0] >= 'a' && s[0] <= 'h' && s[1] >= '1' && s[1] <= '8') p->ep = (signed char)((s[1] - '1') * 8 + s[0] - 'a');
  return 1;
}

chess_move chess_uci(const chess_pos *p, const char *t, u32 len)
{
  chess_move all[CHESS_MOVES_MAX];
  int n, i, from, to, promo = 0;
  if (len < 4 || len > 5 || t[0] < 'a' || t[0] > 'h' || t[1] < '1' || t[1] > '8' || t[2] < 'a' || t[2] > 'h' || t[3] < '1' || t[3] > '8') return 0;
  from = (t[1] - '1') * 8 + t[0] - 'a'; to = (t[3] - '1') * 8 + t[2] - 'a';
  if (len == 5) { promo = t[4] == 'n' ? 1 : t[4] == 'b' ? 2 : t[4] == 'r' ? 3 : t[4] == 'q' ? 4 : 0; if (!promo) return 0; }
  if (kind(p->b[from]) == 'K' && mine(p, p->b[to]) && kind(p->b[to]) == 'R') to = to > from ? from + 2 : from - 2;
  n = chess_legal(p, all);
  for (i = 0; i < n; i++) if (MV_FROM(all[i]) == from && MV_TO(all[i]) == to && MV_PROMO(all[i]) == promo) return all[i];
  return 0;
}

void chess_uci_text(char o[6], chess_move m)
{
  o[0] = (char)('a' + (MV_FROM(m) & 7)); o[1] = (char)('1' + (MV_FROM(m) >> 3));
  o[2] = (char)('a' + (MV_TO(m) & 7)); o[3] = (char)('1' + (MV_TO(m) >> 3));
  o[4] = MV_PROMO(m) ? "nbrq"[MV_PROMO(m) - 1] : 0; o[5] = 0;
}

void chess_san(char o[10], const chess_pos *p, chess_move m)
{
  chess_move all[CHESS_MOVES_MAX];
  chess_pos q = *p;
  int from = MV_FROM(m), to = MV_TO(m), n = 0, i, many;
  char k = kind(p->b[from]);
  int takes = p->b[to] || (k == 'P' && ((from ^ to) & 7));
  if (k == 'K' && (to - from == 2 || from - to == 2)) { st_copy(o, 10, to > from ? "O-O" : "O-O-O"); n = (int)st_len(o); }
  else {
    if (k == 'P') { if (takes) o[n++] = (char)('a' + (from & 7)); }
    else {
      int others = 0, file = 0, rank = 0;
      o[n++] = k;
      many = chess_legal(p, all);
      for (i = 0; i < many; i++) {
        int g = MV_FROM(all[i]);
        if (MV_TO(all[i]) != to || g == from || p->b[g] != p->b[from]) continue;
        others++;
        if ((g & 7) == (from & 7)) file++;
        if ((g >> 3) == (from >> 3)) rank++;
      }
      if (others && (!file || rank)) o[n++] = (char)('a' + (from & 7));
      if (others && file) o[n++] = (char)('1' + (from >> 3));
    }
    if (takes) o[n++] = 'x';
    o[n++] = (char)('a' + (to & 7)); o[n++] = (char)('1' + (to >> 3));
    if (MV_PROMO(m)) { o[n++] = '='; o[n++] = "NBRQ"[MV_PROMO(m) - 1]; }
  }
  chess_make(&q, m);
  if (chess_check(&q) >= 0) o[n++] = chess_legal(&q, all) ? '+' : '#';
  o[n] = 0;
}

chess_move chess_from_san(const chess_pos *p, const char *t, u32 len)
{
  chess_move all[CHESS_MOVES_MAX];
  char s[10];
  int n = chess_legal(p, all), i;
  u32 j;
  while (len && (t[len - 1] == '+' || t[len - 1] == '#' || t[len - 1] == '!' || t[len - 1] == '?')) len--;
  for (i = 0; i < n; i++) {
    chess_san(s, p, all[i]);
    for (j = 0; j < len && s[j] == t[j]; j++) {}
    if (j == len && (!s[j] || s[j] == '+' || s[j] == '#')) return all[i];
  }
  return 0;
}

void chess_board(char o[65], const chess_pos *p)
{
  int i;
  for (i = 0; i < 64; i++) { char c = p->b[(7 - i / 8) * 8 + i % 8]; o[i] = c ? c : '.'; }
  o[64] = 0;
}
