/* engine.h - the computer opponent in the car: needs neither a login nor the internet */
#pragma once
#include "chess.h"

/* a move for the side to move, 0 if there is none. level 1..8. past: the positions of the game so far, so that it does not
 * repeat them when it stands well. stopped() is asked every few milliseconds. Not for two threads at a time. */
chess_move engine_move(const chess_pos *p, int level, const chess_pos *past, u32 npast, int (*stopped)(void));
u32 engine_nodes(void);                               /* how many positions the last one looked at */
