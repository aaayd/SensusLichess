/* app.h - the service of the chess app: the connection to Lichess, the game, the address for the screen */
#pragma once
#include "util/util.h"
#include "link.h"

#define APP_ID "0x000000D9"
#define API_PORT 47190

extern char g_app[300], g_data[300];                  /* the app's folder and the one for its data, without a \ at the end */
extern link_block *g_link;

void li_start(void);
void li_state_json(st_buf *b, u32 rev);               /* short when nothing has changed since rev */
void li_at_json(st_buf *b, u32 ply);                  /* the board after that many half-moves */
/* 0: done or on its way, else why not */
const char *li_login(const char *token);
const char *li_signin(int on);                        /* a new picture for the phone to log in with; 0: the page was left */
const char *li_logout(void);
const char *li_home(void);                            /* leaves the board; reads the list of games */
const char *li_open(const char *id);
const char *li_seek(int minutes, int inc, int rated);
const char *li_seek_stop(void);
const char *li_ai(int level, int minutes, int inc, const char *colour);      /* minutes 0: without a clock */
const char *li_local(int level, const char *colour);   /* the computer in the car: no login, no internet */
const char *li_two(int minutes, int inc);              /* two people at this screen */
const char *li_challenge(const char *user, int minutes, int inc, int rated);
const char *li_answer(const char *id, int yes);       /* to a challenge; no to one of our own takes it back */
const char *li_move(const char *uci);
const char *li_act(const char *what);                 /* resign abort draw nodraw back noback claim again rematch */
const char *li_tv(void);
const char *li_puzzle(const char *difficulty);        /* "" as before */
const char *li_puzzle_help(int all);                  /* 0: which piece, 1: play the solution */
const char *li_set(const char *key, const char *value);

int api_serve(u16 port);
