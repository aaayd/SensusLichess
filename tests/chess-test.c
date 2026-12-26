/* counts the legal moves of known positions (perft) and compares with the published numbers; reads and writes moves */
#include <stdio.h>
#include <stdlib.h>
#include "chess.h"
void *pl_alloc(u32 n) { return calloc(1, n); }
void pl_free(void *p) { free(p); }
static unsigned long long perft(const chess_pos *p, int d)
{
  chess_move m[CHESS_MOVES_MAX]; int n = chess_legal(p, m), i; unsigned long long t = 0;
  if (d == 1) return (unsigned long long)n;
  for (i = 0; i < n; i++) { chess_pos q = *p; chess_make(&q, m[i]); t += perft(&q, d - 1); }
  return t;
}
int main(void)
{
  static const struct { const char *fen; int d; unsigned long long n; } T[] = {
    { CHESS_START, 5, 4865609 }, { "r3k2r/p1ppqpb1/bn2pnp1/3PN3/1p2P3/2N2Q1p/PPPBBPPP/R3K2R w KQkq - 0 1", 4, 4085603 },
    { "8/2p5/3p4/KP5r/1R3p1k/8/4P1P1/8 w - - 0 1", 5, 674624 }, { "r3k2r/Pppp1ppp/1b3nbN/nP6/BBP1P3/q4N2/Pp1P2PP/R2Q1RK1 w kq - 0 1", 4, 422333 },
    { "rnbq1k1r/pp1Pbppp/2p5/8/2B5/8/PPP1NnPP/RNBQK2R w KQ - 1 8", 4, 2103487 }, { "r4rk1/1pp1qppp/p1np1n2/2b1p1B1/2B1P1b1/P1NP1N2/1PP1QPPP/R4RK1 w - - 0 10", 4, 3894594 } };
  int bad = 0, games = 0; unsigned i; u32 seed = 7, plies = 0;
  for (i = 0; i < sizeof T / sizeof *T; i++) { chess_pos p; unsigned long long n; chess_fen(&p, T[i].fen); n = perft(&p, T[i].d); printf("%s  perft %d of position %u: %llu\n", n == T[i].n ? "ok  " : "FAIL", T[i].d, i + 1, n); bad += n != T[i].n; }
  for (; games < 400; games++) {                /* what is written can be read back as the same move, in random games */
    chess_pos p; int k; chess_fen(&p, CHESS_START);
    for (k = 0; k < 160; k++, plies++) {
      chess_move m[CHESS_MOVES_MAX], x; char s[10], u[6]; int n = chess_legal(&p, m);
      if (!n) break;
      seed = seed * 1103515245u + 12345u; x = m[(seed >> 8) % (u32)n];
      chess_san(s, &p, x); chess_uci_text(u, x);
      if (chess_from_san(&p, s, st_len(s)) != x || chess_uci(&p, u, st_len(u)) != x) { printf("FAIL  %s %s\n", s, u); bad++; }
      chess_make(&p, x);
    }
  }
  printf("ok    %u moves of random games written and read back\n", plies);
  { chess_pos p; chess_fen(&p, "r3k2r/8/8/8/8/8/8/R3K2R w KQkq - 0 1"); if (MV_TO(chess_uci(&p, "e1h1", 4)) != 6 || MV_TO(chess_uci(&p, "e1a1", 4)) != 2) { puts("FAIL  castling onto the rook"); bad++; } else puts("ok    castling written onto the rook"); }
  return bad != 0;
}
