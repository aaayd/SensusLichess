/* chess.h - the rules of chess: positions, legal moves, and how moves are written. Standard chess only. */
#pragma once
#include "util/util.h"

typedef struct {
  char b[64];                 /* a1 = 0, b1 = 1 ... h8 = 63; "PNBRQKpnbrqk", 0 for an empty square */
  u8 black;                   /* 1: black is to move */
  u8 castle;                  /* 1 K, 2 Q, 4 k, 8 q */
  signed char ep;             /* the square a pawn can be taken on in passing, or -1 */
} chess_pos;

typedef u16 chess_move;       /* from | to << 6 | promotion << 12 (0 none, 1 n, 2 b, 3 r, 4 q) */
#define MV_FROM(m) ((int)((m) & 63))
#define MV_TO(m) ((int)(((m) >> 6) & 63))
#define MV_PROMO(m) ((int)((m) >> 12))
#define CHESS_MOVES_MAX 256
#define CHESS_START "rnbqkbnr/pppppppp/8/8/8/8/PPPPPPPP/RNBQKBNR w KQkq - 0 1"

int chess_fen(chess_pos *p, const char *fen);                          /* 1 ok. Only the board is needed; the rest has defaults */
int chess_legal(const chess_pos *p, chess_move *out);                  /* how many */
int chess_rough(const chess_pos *p, chess_move *out, int takes);       /* for the computer: quicker, may leave the king in check */
int chess_exposed(const chess_pos *p);                                 /* the side that has just moved can lose its king: the move was not legal */
void chess_make(chess_pos *p, chess_move m);
int chess_check(const chess_pos *p);                                   /* the square of the king to move when it is attacked, else -1 */
chess_move chess_uci(const chess_pos *p, const char *text, u32 len);   /* the legal move "e2e4", "e7e8q", also castling as "e1h1"; 0: it is none */
void chess_uci_text(char out[6], chess_move m);
void chess_san(char out[10], const chess_pos *p, chess_move m);        /* "Nbd7+", before the move is made */
chess_move chess_from_san(const chess_pos *p, const char *text, u32 len);
void chess_board(char out[65], const chess_pos *p);                    /* a8 first, h1 last, '.' for an empty square: for the screen */
