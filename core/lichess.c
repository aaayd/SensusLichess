/* lichess.c - everything between the screen and lichess.org, over its public Board API (https://lichess.org/api).
 *
 * Against the computer in the car (engine.c) nothing goes online; the game lies in data\game.txt.
 * Six threads; one is the computer, one the login by phone, four have a connection of its own:
 *   worker   one request after the other: moves, answers, puzzles. Its connection is kept, so that a move goes out at once
 *   events   /api/stream/event: games that begin and end, challenges; open while somebody is logged in and looking
 *   stream   the game on the board, or Lichess TV: one line for each move
 *   seek     the search for an opponent, which lasts as long as its connection
 * What is on the board changes only by what the stream says. A move of one's own is shown at once and called pending until then.
 * The token is never written to the log. */
#include "app.h"
#include "chess.h"
#include "engine.h"
#include "qr.h"
#include "platform/platform.h"
#include "net/net.h"

#define PLIES_MAX 1200
#define LINE_MAX 24576u
#define GAMES_MAX 20
#define CALLS_MAX 6
#define STREAM_PATIENCE 45000u                        /* Lichess sends at least an empty line every few seconds */

enum { K_NONE, K_PLAY, K_TV, K_PUZZLE };
enum { NET_WAIT, NET_OK, NET_LOST };
enum { P_PLAY, P_WRONG, P_SOLVED, P_SHOWN };

typedef struct { char name[40], id[40], title[8]; u32 rating, ai; int unsure; } player;
typedef struct { char id[16], opp[40], speed[16]; u32 rating, ai, left; int black, my_turn, clocked; } listed;
typedef struct { char id[16], name[40], speed[16], clock[16]; u32 rating; int rated, playable; } call;

/* ---- all of this under pl_lock ------------------------------------------------------------- */

static struct {
  int kind, net, loaded, over;
  int local;                                          /* the level of the computer in the car, 0: a game on Lichess */
  int two;                                            /* two people at this screen; "me" is then whoever is to move */
  char id[16];
  player who[2];                                      /* 0 white, 1 black */
  int me;                                             /* 0, 1; -1 nobody */
  int below;                                          /* whose side is at the bottom */
  int rated, clocked, foreign;                        /* foreign: a kind of chess these rules do not know */
  char speed[16], variant[32], status[28];
  u32 initial, inc;                                   /* ms */
  chess_pos start, pos;                               /* pos: after all moves of the stream */
  chess_move mv[PLIES_MAX]; char san[PLIES_MAX][10]; u32 n;
  char last[6];
  u32 clock[2], clock_at;
  int winner, draw[2], back[2], gone, diff, has_diff; u32 gone_at, gone_s;
  chess_move pending; u32 pending_n;
  char solution[40][6]; u32 steps, step, reply_at; int pstate, helped, hint; u32 prating; char themes[100];
} g;

static char g_token[600], g_try[600], g_me[40], g_name[40];
static u32 g_perf[4];                                 /* rapid, classical, blitz, puzzle */
static int g_login_busy, g_events_up;
static char g_login_error[160], g_error[200], g_note[200], g_diff[12] = "normal";
static u32 g_note_n, g_rev = 1, g_seen, g_gen;        /* g_gen: another board is shown from now on */
static listed g_games[GAMES_MAX]; static u32 g_ngames;
static call g_calls[CALLS_MAX]; static u32 g_ncalls;
static struct { int on, rated, minutes, inc; u32 since, gen; } g_seek;
static struct { char id[16], name[40]; } g_sent;
static struct { int level, minutes, inc; } g_ai;
static int g_confirm, g_rotate = 1;                   /* rotate: with two people the board turns to the one who is to move */

static void changed(void) { g_rev++; }
static int seen(u32 ms) { return g_seen && (int)(pl_ticks() - g_seen) < (int)ms; }      /* g_seen may be 1 ms ahead */
static void note(const char *t) { st_copy(g_note, sizeof g_note, t); g_note_n++; changed(); }

/* what a failed connection means, in a few words for the screen */
static const char *plain(const char *err)
{
  return st_find(err, "clock") ? "The secure connection failed. Is the car's date right?" : "No connection to Lichess";
}
static void trouble(const char *err) { const char *t = err ? plain(err) : ""; if (!st_eq(g_error, t)) { st_copy(g_error, sizeof g_error, t); changed(); } }

static void tile(void)
{
  const char *t = g.kind == K_PLAY && g.loaded && !g.over ? g.two ? (g.pos.black ? "Black to move" : "White to move") : (g.pos.black == g.me && !g.pending ? "Your move" : "Waiting for a move") : "";
  u32 q;
  if (st_eq(g_link->tile_text, t) && g_link->tile_seq) return;
  q = g_link->tile_seq | 1;
  LINK_STORE(g_link->tile_seq, q);
  st_copy(g_link->tile_text, sizeof g_link->tile_text, t);
  LINK_STORE(g_link->tile_seq, q + 1);
}

/* ---- the jobs of the worker ------------------------------------------------------------------ */

enum { J_ACCOUNT, J_PLAYING, J_MOVE, J_ACT, J_AI, J_CHALLENGE, J_ACCEPT, J_PUZZLE };
typedef struct { int kind, tries; u32 gen, not_before; char method[8], path[200], body[160], id[16]; } job;
static job g_jobs[12]; static u32 g_njobs;

static const char *enqueue(int kind, const char *method, const char *path, const char *body)
{
  job *j;
  u32 i;
  for (i = 0; i < g_njobs; i++) if (g_jobs[i].kind == kind && (kind == J_PLAYING || kind == J_PUZZLE)) return 0;
  if (g_njobs >= sizeof g_jobs / sizeof *g_jobs) return "Too much at once. Wait a moment.";
  j = &g_jobs[g_njobs++];
  memset(j, 0, sizeof *j);
  j->kind = kind; j->gen = g_gen;
  st_copy(j->method, sizeof j->method, method); st_copy(j->path, sizeof j->path, path); st_copy(j->body, sizeof j->body, body ? body : "");
  return 0;
}

/* ---- the board ---------------------------------------------------------------------------------- */

static void two_leave(void);
static void board_clear(int kind, const char *id)
{
  two_leave();
  g_gen++;
  memset(&g, 0, sizeof g);
  g.kind = kind; g.me = -1; g.winner = -1; g.hint = -1; g.gone = 0;
  st_copy(g.id, sizeof g.id, id);
  chess_fen(&g.start, CHESS_START); g.pos = g.start;
  tile(); changed();
}

static void read_player(player *p, js_node *n)
{
  const char *name = js_str(n, "name", js_str(n, "username", ""));
  memset(p, 0, sizeof *p);
  p->ai = js_num(n, "aiLevel", js_num(n, "ai", 0));
  if (p->ai) st_copy(p->name, sizeof p->name, "Lichess computer"); else st_copy(p->name, sizeof p->name, *name ? name : "Anonymous");
  st_copy(p->id, sizeof p->id, js_str(n, "id", ""));
  st_copy(p->title, sizeof p->title, js_str(n, "title", ""));
  p->rating = js_num(n, "rating", 0);
  p->unsure = js_bool(n, "provisional", 0);
}

static void take_moves(const char *t)
{
  u32 i = 0, len;
  chess_pos p = g.start;
  for (;; t += len) {
    chess_move m;
    while (*t == ' ') t++;
    for (len = 0; t[len] && t[len] != ' '; len++) {}
    if (!len || i >= PLIES_MAX) break;
    if (i < g.n) {                                     /* known already? */
      char u[6];
      chess_uci_text(u, g.mv[i]);
      if (st_len(u) == len && st_starts(t, u)) { chess_make(&p, g.mv[i++]); continue; }
      g.n = i;
    }
    m = chess_uci(&p, t, len);
    if (!m) { g.foreign = 1; break; }
    chess_san(g.san[i], &p, m);
    chess_make(&p, m);
    g.mv[i++] = m; g.n = i;
  }
  g.n = i; g.pos = p;
  if (i) chess_uci_text(g.last, g.mv[i - 1]); else g.last[0] = 0;
}

static void take_state(js_node *s)
{
  const char *w = js_str(s, "winner", "");
  u32 before = g.n;
  int was = g.over;
  if (!g.foreign) take_moves(js_str(s, "moves", ""));
  if (g.pending && g.n != g.pending_n) g.pending = 0;
  g.clock[0] = js_num(s, "wtime", 0); g.clock[1] = js_num(s, "btime", 0); g.clock_at = pl_ticks();
  st_copy(g.status, sizeof g.status, js_str(s, "status", "started"));
  g.over = !st_eq(g.status, "started") && !st_eq(g.status, "created");
  g.winner = st_eq(w, "white") ? 0 : st_eq(w, "black") ? 1 : -1;
  g.draw[0] = js_bool(s, "wdraw", 0); g.draw[1] = js_bool(s, "bdraw", 0);
  g.back[0] = js_bool(s, "wtakeback", 0); g.back[1] = js_bool(s, "btakeback", 0);
  if (g.n != before) g.gone = 0;
  g.loaded = 1;
  if (g.over && !was) {
    pl_log("game over after %u half-moves: %s", g.n, g.status);
    g.pending = 0; g.gone = 0;
    enqueue(J_ACCOUNT, "GET", "/api/account", 0);      /* the new rating */
  }
}

static void play_line(js_node *o)
{
  const char *type = js_str(o, "type", "");
  if (st_eq(type, "gameFull")) {
    js_node *c = js_get(o, "clock"), *v = js_get(o, "variant");
    const char *fen = js_str(o, "initialFen", "startpos"), *key = js_str(v, "key", "standard");
    read_player(&g.who[0], js_get(o, "white")); read_player(&g.who[1], js_get(o, "black"));
    g.me = g_me[0] && st_ieq(g.who[1].id, g_me) ? 1 : g_me[0] && st_ieq(g.who[0].id, g_me) ? 0 : -1;
    g.below = g.me == 1;
    g.rated = js_bool(o, "rated", 0);
    st_copy(g.speed, sizeof g.speed, js_str(o, "speed", ""));
    st_copy(g.variant, sizeof g.variant, js_str(v, "name", ""));
    g.clocked = c && c->type == JS_OBJ;
    g.initial = js_num(c, "initial", 0); g.inc = js_num(c, "increment", 0);
    g.foreign = !st_eq(key, "standard") && !st_eq(key, "fromPosition");
    if (st_eq(fen, "startpos")) fen = CHESS_START;
    if (!chess_fen(&g.start, fen)) g.foreign = 1;
    g.n = 0;
    take_state(js_get(o, "state"));
  } else if (st_eq(type, "gameState")) take_state(o);
  else if (st_eq(type, "opponentGone")) { g.gone = js_bool(o, "gone", 0); g.gone_s = js_num(o, "claimWinInSeconds", 0); g.gone_at = pl_ticks(); }
  else return;
  tile(); changed();
}

static void tv_line(js_node *o)
{
  js_node *d = js_get(o, "d"), *p;
  if (st_eq(js_str(o, "t", ""), "featured")) {
    st_copy(g.id, sizeof g.id, js_str(d, "id", ""));
    g.below = st_eq(js_str(d, "orientation", ""), "black");
    for (p = js_get(d, "players") ? js_get(d, "players")->child : 0; p; p = p->next) {
      int c = st_eq(js_str(p, "color", ""), "black");
      read_player(&g.who[c], js_get(p, "user"));
      g.who[c].rating = js_num(p, "rating", 0);
      g.clock[c] = js_num(p, "seconds", 0) * 1000u;
    }
    g.last[0] = 0;
  } else {
    st_copy(g.last, sizeof g.last, js_str(d, "lm", ""));
    g.clock[0] = js_num(d, "wc", 0) * 1000u; g.clock[1] = js_num(d, "bc", 0) * 1000u;
  }
  chess_fen(&g.pos, js_str(d, "fen", ""));
  g.clock_at = pl_ticks(); g.clocked = 1; g.loaded = 1;
  changed();
}

/* ---- the stream of the board ------------------------------------------------------------------------- */

static u32 g_stream_gen;
static int stream_wanted(void)
{
  return (g.kind == K_TV && seen(8000)) || (g.kind == K_PLAY && !g.local && !g.two && !g.over && (g.clocked || !g.loaded || seen(60000)));
}
static int stream_stopped(void) { return g_stream_gen != g_gen || !stream_wanted(); }

static void nap(u32 ms, int (*stopped)(void)) { u32 t = pl_ticks(); while (pl_ticks() - t < ms && !stopped()) pl_sleep(50); }

static void stream_thread(void *arg)
{
  hc *c = pl_alloc(sizeof *c);
  char *line = pl_alloc(LINE_MAX), path[80], token[600];
  u32 tries = 0, last_gen = 0;
  (void)arg;
  if (!c || !line) return;
  hc_init(c, STREAM_PATIENCE, stream_stopped);
  for (;;) {
    int n, want, tv;
    u32 t0, lines = 0;
    pl_lock();
    g_stream_gen = g_gen; want = stream_wanted(); tv = g.kind == K_TV;
    st_fmt(path, sizeof path, tv ? "/api/tv/feed" : "/api/board/game/stream/%s", g.id);
    st_copy(token, sizeof token, tv ? "" : g_token);
    pl_unlock();
    if (!want) { pl_sleep(60); continue; }
    if (g_stream_gen != last_gen) { tries = 0; last_gen = g_stream_gen; }
    n = hc_request(c, "GET", path, token, 0, 0);
    t0 = pl_ticks();
    pl_lock();
    if (g_stream_gen == g_gen) {
      if (!n && c->status == 200) { g.net = NET_OK; trouble(0); changed(); }
      else if (!n && (c->status == 404 || c->status == 401)) { g.over = 1; g.loaded = 1; st_copy(g.status, sizeof g.status, "unavailable"); changed(); }
    }
    pl_unlock();
    if (!n && c->status == 200) {
      pl_log("%s: connected", tv ? "TV" : "game");
      while ((n = hc_line(c, line, LINE_MAX)) >= 0) {
        js_arena a = { 0 };
        js_node *o;
        if (!n) continue;
        lines++;
        o = js_parse(line, (u32)n, &a);
        pl_lock();
        if (g_stream_gen == g_gen && o) { if (tv) tv_line(o); else play_line(o); }
        pl_unlock();
        js_free(&a);
      }
      tries = 0;
      pl_log("%s: the connection ended after %u s, %u lines, longest silence %u ms%s%s", tv ? "TV" : "game", (pl_ticks() - t0) / 1000u, lines, c->gap, c->over ? "" : ": ", c->over ? "" : c->err);
    } else pl_log("%s: %u %s", tv ? "TV" : "game", c->status, n ? c->err : "");
    pl_lock();
    want = !stream_stopped();
    if (want) { g.net = NET_LOST; if (n && !c->over && c->err[0]) trouble(c->err); changed(); }
    pl_unlock();
    n = c->status == 429;
    hc_close(c);
    if (want) nap(n ? 60000u : tries < 4 ? 500u << tries : 10000u, stream_stopped);
    tries++;
  }
}

/* ---- the search for an opponent ------------------------------------------------------------------------ */

static u32 g_seek_gen;
static int seek_stopped(void) { return !g_seek.on || g_seek.gen != g_seek_gen || !seen(12000); }

static void error_text(st_buf *b, u32 status, char *out, u32 cap)
{
  js_arena a = { 0 };
  js_node *o = b->len ? js_parse(b->p, b->len, &a) : 0, *e = js_get(o, "error");
  if (status == 429) st_copy(out, cap, "Lichess asks for a pause. Try again in a minute.");
  else if (e && e->type == JS_STR) st_copy(out, cap, e->str);
  else st_fmt(out, cap, "Lichess did not accept that (%u).", status);
  js_free(&a);
}

static void seek_thread(void *arg)
{
  hc *c = pl_alloc(sizeof *c);
  char body[120], token[600], why[200];
  (void)arg;
  if (!c) return;
  hc_init(c, STREAM_PATIENCE, seek_stopped);
  for (;;) {
    st_buf b;
    int n;
    u32 t0;
    pl_lock();
    n = g_seek.on; g_seek_gen = g_seek.gen;
    st_fmt(body, sizeof body, "rated=%s&time=%d&increment=%d&variant=standard", g_seek.rated ? "true" : "false", g_seek.minutes, g_seek.inc);
    st_copy(token, sizeof token, g_token);
    pl_unlock();
    if (!n) { pl_sleep(80); continue; }
    for (t0 = pl_ticks(); !g_events_up && pl_ticks() - t0 < 15000u && !seek_stopped(); ) pl_sleep(50);      /* else the start of the game could be missed */
    sb_init(&b); why[0] = 0;
    n = hc_request(c, "POST", "/api/board/seek", token, "application/x-www-form-urlencoded", body);
    if (!n && c->status == 200) { char t[80]; pl_log("looking for an opponent"); while (hc_line(c, t, sizeof t) >= 0) {} }
    else if (!n) { hc_body(c, &b, 4096); error_text(&b, c->status, why, sizeof why); }
    else st_copy(why, sizeof why, plain(c->err));
    pl_log("search ended: %u %s", c->status, why[0] ? why : c->over ? "" : c->err);
    sb_free(&b);
    hc_close(c);
    if (!why[0]) nap(4000, seek_stopped);              /* found: the event comes at about the same time */
    pl_lock();
    if (g_seek.on && g_seek.gen == g_seek_gen) {
      int there = seen(12000);
      g_seek.on = 0; changed();
      if (why[0]) note(why); else if (there) note("Nobody was found. Try again, or another time.");
    }
    pl_unlock();
  }
}

/* ---- games that begin and end, challenges ---------------------------------------------------------------- */

static int g_events_stop;                             /* somebody else logs in */
static int events_wanted(void) { return g_token[0] && g_me[0] && !g_events_stop && (seen(60000) || (g.kind == K_PLAY && !g.two && !g.over && g.clocked)); }
static int events_stopped(void) { return !events_wanted(); }

static int find_game(const char *id) { u32 i; for (i = 0; i < g_ngames; i++) if (st_eq(g_games[i].id, id)) return (int)i; return -1; }

static void read_listed(listed *l, js_node *n)
{
  js_node *o = js_get(n, "opponent");
  player p;
  memset(l, 0, sizeof *l);
  read_player(&p, o);
  st_copy(l->id, sizeof l->id, js_str(n, "gameId", ""));
  st_copy(l->opp, sizeof l->opp, p.name); l->rating = p.rating; l->ai = p.ai;
  st_copy(l->speed, sizeof l->speed, js_str(n, "speed", ""));
  l->black = st_eq(js_str(n, "color", ""), "black");
  l->my_turn = js_bool(n, "isMyTurn", 0);
  l->clocked = js_get(n, "secondsLeft") != 0 && !st_eq(l->speed, "correspondence"); l->left = js_num(n, "secondsLeft", 0);
}

static void drop_call(const char *id)
{
  u32 i;
  for (i = 0; i < g_ncalls; i++) if (st_eq(g_calls[i].id, id)) { for (; i + 1 < g_ncalls; i++) g_calls[i] = g_calls[i + 1]; g_ncalls--; changed(); return; }
}

static void event_line(js_node *o)
{
  const char *type = js_str(o, "type", ""), *id;
  js_node *n = js_get(o, "game"), *c = js_get(o, "challenge");
  int i;
  if (st_eq(type, "gameStart") && n) {
    listed l;
    const char *src = js_str(n, "source", "");
    int known;
    read_listed(&l, n);
    i = find_game(l.id); known = i >= 0;
    if (!known && g_ngames < GAMES_MAX) i = (int)g_ngames++;
    if (i >= 0) g_games[i] = l;
    drop_call(l.id);
    if (st_eq(g_sent.id, l.id) || (g_seek.on && !known && !js_bool(n, "hasMoved", 0) && !l.ai && !st_eq(src, "friend"))) {
      g_sent.id[0] = 0; g_seek.on = 0;
      if (!st_eq(g.id, l.id)) board_clear(K_PLAY, l.id);
    }
  } else if (st_eq(type, "gameFinish") && n) {
    js_node *d = js_get(n, "ratingDiff");
    id = js_str(n, "gameId", "");
    if (g.kind == K_PLAY && st_eq(g.id, id) && d) { g.diff = (int)js_real(n, "ratingDiff", 0); g.has_diff = 1; }
    if ((i = find_game(id)) >= 0) { for (; i + 1 < (int)g_ngames; i++) g_games[i] = g_games[i + 1]; g_ngames--; }
  } else if (st_eq(type, "challenge") && c) {
    js_node *from = js_get(c, "challenger"), *tc = js_get(c, "timeControl");
    const char *key = js_str(js_get(c, "variant"), "key", "");
    id = js_str(c, "id", "");
    if (st_ieq(js_str(from, "id", ""), g_me)) return;                /* our own */
    drop_call(id);
    if (g_ncalls < CALLS_MAX) {
      call *k = &g_calls[g_ncalls++];
      memset(k, 0, sizeof *k);
      st_copy(k->id, sizeof k->id, id); st_copy(k->name, sizeof k->name, js_str(from, "name", "Anonymous"));
      k->rating = js_num(from, "rating", 0); k->rated = js_bool(c, "rated", 0);
      st_copy(k->speed, sizeof k->speed, js_str(c, "speed", "")); st_copy(k->clock, sizeof k->clock, js_str(tc, "show", ""));
      k->playable = (st_eq(key, "standard") || st_eq(key, "fromPosition")) && !st_eq(k->speed, "bullet") && !st_eq(k->speed, "ultraBullet");
    }
  } else if ((st_eq(type, "challengeCanceled") || st_eq(type, "challengeDeclined")) && c) {
    id = js_str(c, "id", "");
    drop_call(id);
    if (st_eq(g_sent.id, id)) { char t[120]; st_fmt(t, sizeof t, "%s does not want to play now.", g_sent.name); g_sent.id[0] = 0; if (st_eq(type, "challengeDeclined")) note(t); }
  } else return;
  changed();
}

static void events_thread(void *arg)
{
  hc *c = pl_alloc(sizeof *c);
  char *line = pl_alloc(LINE_MAX), token[600];
  u32 tries = 0;
  (void)arg;
  if (!c || !line) return;
  hc_init(c, STREAM_PATIENCE, events_stopped);
  for (;;) {
    int n, want;
    u32 t0, wait;
    pl_lock(); g_events_stop = 0; want = events_wanted(); st_copy(token, sizeof token, g_token); pl_unlock();
    if (!want) { pl_sleep(100); continue; }
    n = hc_request(c, "GET", "/api/stream/event", token, 0, 0);
    t0 = pl_ticks();
    if (!n && c->status == 200) {
      pl_log("events: connected");
      pl_lock(); g_events_up = 1; g_ncalls = 0; trouble(0); changed(); pl_unlock();
      while ((n = hc_line(c, line, LINE_MAX)) >= 0) {
        js_arena a = { 0 };
        js_node *o;
        if (!n) continue;
        o = js_parse(line, (u32)n, &a);
        pl_lock(); if (o && !events_stopped()) event_line(o); pl_unlock();
        js_free(&a);
      }
      if (pl_ticks() - t0 > 20000u) tries = 0;
      pl_log("events: the connection ended after %u s, longest silence %u ms%s%s", (pl_ticks() - t0) / 1000u, c->gap, c->over ? "" : ": ", c->over ? "" : c->err);
    } else pl_log("events: %u %s", c->status, n ? c->err : "");
    pl_lock();
    g_events_up = 0;
    if (n && !c->over && !events_stopped() && c->err[0]) trouble(c->err);
    if (c->status == 401 && !events_stopped()) { g_me[0] = g_name[0] = g_token[0] = 0; st_copy(g_login_error, sizeof g_login_error, "Lichess no longer accepts the code. Make a new one."); }
    changed();
    pl_unlock();
    wait = c->status == 429 ? 60000u : tries < 5 ? 1000u << tries : 30000u;
    hc_close(c);
    nap(wait, events_stopped);
    tries++;
  }
}

/* ---- puzzles ------------------------------------------------------------------------------------------------ */

static int puzzle_take(js_node *o)
{
  js_node *p = js_get(o, "puzzle"), *s;
  const char *fen = js_str(p, "fen", ""), *t = js_str(js_get(o, "game"), "pgn", "");
  u32 len;
  if (!p) return 0;
  board_clear(K_PUZZLE, js_str(p, "id", ""));
  if (*fen) { if (!chess_fen(&g.pos, fen)) return 0; st_copy(g.last, sizeof g.last, js_str(p, "lastMove", "")); }
  else for (;; t += len) {                             /* the game up to there, move by move */
    chess_move m;
    while (*t == ' ') t++;
    for (len = 0; t[len] && t[len] != ' '; len++) {}
    if (!len) break;
    if (!(m = chess_from_san(&g.pos, t, len))) return 0;
    chess_make(&g.pos, m); chess_uci_text(g.last, m);
  }
  g.start = g.pos;
  for (s = js_get(p, "solution") ? js_get(p, "solution")->child : 0; s && g.steps < 40; s = s->next) if (s->type == JS_STR) st_copy(g.solution[g.steps++], 6, s->str);
  if (!g.steps || !chess_uci(&g.pos, g.solution[0], st_len(g.solution[0]))) return 0;
  g.prating = js_num(p, "rating", 0);
  for (s = js_get(p, "themes") ? js_get(p, "themes")->child : 0; s; s = s->next) if (s->type == JS_STR && st_len(g.themes) + st_len(s->str) + 2 < sizeof g.themes) { if (g.themes[0]) st_cat(g.themes, sizeof g.themes, " "); st_cat(g.themes, sizeof g.themes, s->str); }
  g.me = g.below = g.pos.black; g.loaded = 1; g.net = NET_OK;
  return 1;
}

static void puzzle_step(chess_move m)
{
  chess_uci_text(g.last, m);
  if (g.n < PLIES_MAX) { chess_san(g.san[g.n], &g.pos, m); g.mv[g.n++] = m; }
  chess_make(&g.pos, m);
  g.step++; g.hint = -1;
  if (g.step >= g.steps) { g.pstate = g.pstate == P_SHOWN ? P_SHOWN : P_SOLVED; g.over = 1; }
  changed();
}

/* the other side's answer, and the whole solution when it was asked for: a little later, so that one can follow */
static void puzzle_tick(void)
{
  if (g.kind != K_PUZZLE || !g.reply_at || g.over || (int)(pl_ticks() - g.reply_at) < 0) return;
  g.reply_at = 0;
  { chess_move m = chess_uci(&g.pos, g.solution[g.step], st_len(g.solution[g.step])); if (m) puzzle_step(m); else { g.over = 1; changed(); } }
  if (g.pstate == P_SHOWN && !g.over) g.reply_at = (pl_ticks() + 900u) | 1u;
}

/* ---- the worker ------------------------------------------------------------------------------------------------ */

static void token_path(char *p, u32 cap) { st_fmt(p, cap, "%s\\token.txt", g_data); }

static void finish(job *j, int failed, u32 status, st_buf *b, const char *err)
{
  js_arena a = { 0 };
  js_node *o = 0, *n;
  char t[200], p[340];
  if (failed) st_copy(t, sizeof t, plain(err));
  else if (status >= 300) error_text(b, status, t, sizeof t);
  else { o = b->len ? js_parse(b->p, b->len, &a) : 0; t[0] = 0; }
  if (!failed) trouble(0);
  if (t[0]) pl_log("request %d: %u %s", j->kind, status, failed ? err : t);
  if (j->kind == J_ACCOUNT) {
    int fresh = g_login_busy;
    g_login_busy = 0;
    if (o && js_str(o, "id", "")[0]) {
      static const char *const NAME[4] = { "rapid", "classical", "blitz", "puzzle" };
      int i;
      n = js_get(o, "perfs");
      for (i = 0; i < 4; i++) g_perf[i] = js_num(js_get(n, NAME[i]), "rating", 0);
      st_copy(g_me, sizeof g_me, js_str(o, "id", "")); st_copy(g_name, sizeof g_name, js_str(o, "username", ""));
      if (fresh) { g_events_stop = 1; st_copy(g_token, sizeof g_token, g_try); token_path(p, sizeof p); if (pl_write_all(p, g_token, st_len(g_token))) pl_log("the login cannot be saved"); g_ngames = g_ncalls = 0; pl_log("logged in"); }
      g_try[0] = g_login_error[0] = 0;
      if (fresh || !g_ngames) enqueue(J_PLAYING, "GET", "/api/account/playing?nb=20", 0);
    } else if (fresh) st_copy(g_login_error, sizeof g_login_error, failed ? t : status == 401 ? "Lichess does not know this code. Check every letter, also large and small ones." : t);
    else if (status == 401) { g_token[0] = g_me[0] = g_name[0] = 0; st_copy(g_login_error, sizeof g_login_error, "Lichess no longer accepts the code. Make a new one."); }
    else if (failed) trouble(err);
    if (!fresh && g_token[0] && !g_me[0] && !enqueue(J_ACCOUNT, "GET", "/api/account", 0)) g_jobs[g_njobs - 1].not_before = (pl_ticks() + 5000u) | 1u;      /* a saved login, no connection yet */
  } else if (j->kind == J_PLAYING && o) {
    g_ngames = 0;
    for (n = js_get(o, "nowPlaying") ? js_get(o, "nowPlaying")->child : 0; n && g_ngames < GAMES_MAX; n = n->next) read_listed(&g_games[g_ngames++], n);
  } else if (j->kind == J_MOVE) {
    if (t[0] && j->gen == g_gen && g.pending) { g.pending = 0; note(failed ? "The move could not be sent. Try again." : t); }
  } else if (j->kind == J_AI) {
    if (o && js_str(o, "id", "")[0]) board_clear(K_PLAY, js_str(o, "id", "")); else note(t[0] ? t : "The game did not start.");
  } else if (j->kind == J_CHALLENGE) {
    n = js_get(o, "challenge") ? js_get(o, "challenge") : o;
    if (n && js_str(n, "id", "")[0]) { if (g_sent.id[0] == '?') st_copy(g_sent.id, sizeof g_sent.id, js_str(n, "id", "")); }
    else { g_sent.id[0] = 0; note(t[0] ? t : "The challenge was not sent."); }
  } else if (j->kind == J_ACCEPT) {
    if (t[0]) note(t); else board_clear(K_PLAY, j->id);
  } else if (j->kind == J_PUZZLE) {
    if (j->gen == g_gen) { if (!o || !puzzle_take(o)) { if (g.kind == K_PUZZLE) { g.net = NET_LOST; g.loaded = 0; } note(t[0] ? t : "This puzzle cannot be shown. Try the next."); } }
  } else if (j->kind == J_ACT && t[0]) note(t);
  js_free(&a);
  tile(); changed();
}

static int never(void) { return 0; }

static void worker_thread(void *arg)
{
  hc *c = pl_alloc(sizeof *c);
  job *j = pl_alloc(sizeof *j);
  char token[600];
  (void)arg;
  if (!c || !j) return;
  hc_init(c, 12000u, never);
  for (;;) {
    st_buf b;
    int n = 0, r;
    u32 i, t0;
    pl_lock();
    puzzle_tick();
    for (i = 0; i < g_njobs && !n; i++) if ((int)(pl_ticks() - g_jobs[i].not_before) >= 0 || !g_jobs[i].not_before) { *j = g_jobs[i]; n = 1; for (; i + 1 < g_njobs; i++) g_jobs[i] = g_jobs[i + 1]; g_njobs--; }
    st_copy(token, sizeof token, n && j->kind == J_ACCOUNT && g_login_busy ? g_try : g_token);
    if (n && j->kind == J_MOVE && (j->gen != g_gen || !g.pending)) n = 0;       /* the board says it has arrived, or another one is shown */
    pl_unlock();
    if (!n) { pl_sleep(25); continue; }
    sb_init(&b);
    c->patience = j->kind == J_MOVE ? 7000u : 15000u;
    t0 = pl_ticks();
    r = hc_request(c, j->method, j->path, token, "application/x-www-form-urlencoded", j->body[0] ? j->body : 0);
    if (!r) r = hc_body(c, &b, 400000u);
    if (j->kind == J_MOVE) pl_log("move sent: %s, %u ms", r ? c->err : c->status == 200 ? "accepted" : "refused", pl_ticks() - t0);
    pl_lock();
    if (r && j->kind == J_MOVE && j->tries < 3 && g_njobs < 12) { j->tries++; j->not_before = (pl_ticks() + 800u) | 1u; g_jobs[g_njobs++] = *j; }
    else finish(j, r != 0, c->status, &b, c->err);
    pl_unlock();
    memset(token, 0, sizeof token);
    sb_free(&b);
  }
}

/* ---- what the screen asks for ------------------------------------------------------------------------------------ */

static const char *go(const char *r) { changed(); pl_unlock(); return r; }
#define LOGGED_IN if (!g_me[0] || !g_token[0]) return go("Log in to Lichess first.")

static int good_id(const char *s) { u32 n = 0; for (; *s; s++, n++) if (!st_isdigit(*s) && !(st_lower(*s) >= 'a' && st_lower(*s) <= 'z') && *s != '_' && *s != '-') return 0; return n > 0 && n < 39; }

const char *li_login(const char *t)
{
  char out[600];
  u32 n = 0;
  for (; *t; t++) if (*t != ' ' && *t != '\r' && *t != '\n') { if ((*t != '_' && !st_isdigit(*t) && !(st_lower(*t) >= 'a' && st_lower(*t) <= 'z')) || n + 1 >= sizeof out) return "The code has only letters, digits and _."; out[n++] = *t; }
  out[n] = 0;
  if (n < 8) return "The code is longer than that.";
  pl_lock();
  if (g_login_busy) return go("One moment, the last code is still being checked.");
  st_copy(g_try, sizeof g_try, out); g_login_busy = 1; g_login_error[0] = 0;
  memset(out, 0, sizeof out);
  return go(enqueue(J_ACCOUNT, "GET", "/api/account", 0));
}

const char *li_logout(void)
{
  char p[340];
  pl_lock();
  token_path(p, sizeof p);
  pl_delete(p);
  g_events_stop = 1; g_seek.on = 0; g_sent.id[0] = 0; g_ngames = g_ncalls = 0;
  g_me[0] = g_name[0] = g_token[0] = g_login_error[0] = 0;
  board_clear(K_NONE, "");
  pl_log("logged out");
  return go(0);
}

const char *li_home(void)
{
  static u32 last;
  pl_lock();
  if (g.kind != K_NONE) board_clear(K_NONE, "");
  if (g_me[0] && (!last || pl_ticks() - last > 5000u)) { last = pl_ticks(); enqueue(J_PLAYING, "GET", "/api/account/playing?nb=20", 0); }
  return go(0);
}

/* ---- the login by phone ------------------------------------------------------------------------------------------
 * The picture leads the phone to our page (github.com/aaayd/SensusLichess-login), and that to Lichess. Lichess sends it back to the page
 * with a one-time code, which the page passes on through ppng.io (a public Piping Server): nothing can connect to the unit from outside. The code
 * is worth nothing without the verifier, which never leaves the unit (OAuth 2 with PKCE). None of these go into the log. */

#define LOGIN_PAGE "https://aaayd.github.io/SensusLichess-login/"
#define LOGIN_MS 600000u
enum { S_OFF, S_WAIT, S_CHECK, S_FAILED };
static struct { int state, size; u32 gen, since; char verifier[44], box[23], why[120], qr[QR_TEXT_MAX]; } g_sign;
static u32 g_sign_gen;
static int sign_stopped(void) { return g_sign_gen != g_sign.gen; }

static void base64url(char *out, const u8 *p, u32 n)
{
  static const char A[] = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789-_";
  u32 v = 0, bits = 0;
  for (; n; n--) { v = v << 8 | *p++; for (bits += 8; bits >= 6; ) { bits -= 6; *out++ = A[v >> bits & 63]; } }
  if (bits) *out++ = A[v << (6 - bits) & 63];
  *out = 0;
}

const char *li_signin(int on)
{
  static char pic[QR_TEXT_MAX];
  char verifier[44], challenge[44], box[23], address[140];
  u8 r[32];
  br_sha256_context h;
  int n;
  if (!on) { pl_lock(); g_sign.gen++; g_sign.state = S_OFF; memset(g_sign.verifier, 0, sizeof g_sign.verifier); return go(0); }
  pl_random(r, 32); base64url(verifier, r, 32);
  br_sha256_init(&h); br_sha256_update(&h, verifier, 43); br_sha256_out(&h, r); base64url(challenge, r, 32);
  pl_random(r, 16); base64url(box, r, 16);
  st_fmt(address, sizeof address, LOGIN_PAGE "#%s%s", challenge, box);
  n = qr_make(address, pic, sizeof pic);
  pl_lock();
  if (!n) return go("The picture could not be made.");
  g_sign.gen++; g_sign.state = S_WAIT; g_sign.since = pl_ticks(); g_sign.size = n; g_sign.why[0] = g_login_error[0] = 0;
  st_copy(g_sign.verifier, sizeof g_sign.verifier, verifier); st_copy(g_sign.box, sizeof g_sign.box, box); st_copy(g_sign.qr, sizeof g_sign.qr, pic);
  memset(verifier, 0, sizeof verifier);
  return go(0);
}

static void sign_say(int state, const char *why)
{
  pl_lock();
  if (!sign_stopped() && (g_sign.state != state || !st_eq(g_sign.why, why))) { g_sign.state = state; st_copy(g_sign.why, sizeof g_sign.why, why); if (state == S_FAILED) pl_log("login by phone: %s", why); changed(); }
  pl_unlock();
}

/* the one-time code and the verifier against the access; then the usual login with that */
static void sign_exchange(hc *c, const char *code, const char *verifier)
{
  char body[520], token[600] = "";
  js_arena a = { 0 };
  st_buf b;
  int i, r = -1, again;
  hc_close(c); c->host = 0;
  sign_say(S_CHECK, "");
  st_fmt(body, sizeof body, "grant_type=authorization_code&client_id=SensusLichess&redirect_uri=https%%3A%%2F%%2Faaayd.github.io%%2FSensusLichess-login%%2F&code_verifier=%s&code=%s", verifier, code);
  sb_init(&b);
  for (i = 0; i < 4 && r && !sign_stopped(); i++) {
    if (i) nap(2000u, sign_stopped);
    sb_free(&b); sb_init(&b);
    r = hc_request(c, "POST", "/api/token", "", "application/x-www-form-urlencoded", body);
    if (!r) r = hc_body(c, &b, 20000u);
  }
  memset(body, 0, sizeof body);
  if (!r && c->status == 200) st_copy(token, sizeof token, js_str(js_parse(b.p, b.len, &a), "access_token", ""));
  js_free(&a);
  if (b.p) memset(b.p, 0, b.len);
  sb_free(&b); hc_close(c);
  if (sign_stopped()) { memset(token, 0, sizeof token); return; }
  if (!token[0]) { pl_log("login by phone: %s, %u", r ? c->err : "no access", c->status); sign_say(S_FAILED, r ? "No connection to Lichess." : "Lichess did not accept the login."); return; }
  for (i = 0, again = 1; i < 4 && again; i++) {        /* the code is used up: do not lose the access to one broken connection */
    if (li_login(token)) break;
    for (;;) { int busy; pl_lock(); busy = g_login_busy; again = !g_me[0]; pl_unlock(); if (!busy) break; pl_sleep(50); }
    if (again) pl_sleep(1500);
  }
  memset(token, 0, sizeof token);
  if (again) sign_say(S_FAILED, "No connection to Lichess."); else { pl_lock(); if (!sign_stopped()) { g_sign.state = S_OFF; g_sign.gen++; } changed(); pl_unlock(); }
}

static void signin_thread(void *arg)
{
  hc *c = pl_alloc(sizeof *c);
  (void)arg;
  if (!c) return;
  hc_init(c, 25000u, sign_stopped);
  for (;;) {
    char path[60], verifier[44], line[300], code[200] = "";
    int on, denied = 0, n;
    pl_lock();
    on = g_sign.state == S_WAIT; g_sign_gen = g_sign.gen;
    st_fmt(path, sizeof path, "/sensuslichess-%s", g_sign.box); st_copy(verifier, sizeof verifier, g_sign.verifier);
    n = pl_ticks() - g_sign.since > LOGIN_MS;
    pl_unlock();
    if (!on) { if (c->sock >= 0) hc_close(c); pl_sleep(100); continue; }
    if (n) { sign_say(S_FAILED, "The picture is too old."); continue; }
    c->host = "ppng.io";                               /* it answers once the page has something; until then we ask again and again */
    if (hc_request(c, "GET", path, "", 0, 0)) {
      if (st_starts(c->err, "waiting for the answer")) sign_say(S_WAIT, "");      /* nothing came yet */
      else if (!sign_stopped()) { pl_log("login by phone: %s", c->err); sign_say(S_WAIT, "No connection. Trying again..."); }
    }
    else {
      n = (int)c->status;
      while (hc_line(c, line, sizeof line) >= 0) {
        if (n != 200) continue;
        if (st_eq(line, "denied")) denied = 1;
        else if (st_starts(line, "code ")) {
          char *p = line + 5;
          while (st_isdigit(*p) || (st_lower(*p) >= 'a' && st_lower(*p) <= 'z') || *p == '_' || *p == '-') p++;
          if (!*p && p - line > 9) st_copy(code, sizeof code, line + 5);
        }
      }
      hc_close(c);
      if (n != 200) { pl_log("login by phone: answer %d", n); if (n != 400) { sign_say(S_WAIT, "The login service is busy. Trying again..."); nap(8000u, sign_stopped); } }      /* 400: it still holds our last request */
      else if (!code[0]) sign_say(denied ? S_FAILED : S_WAIT, denied ? "It was not allowed on the phone." : "");
    }
    if (code[0] && !sign_stopped()) sign_exchange(c, code, verifier);
    else nap(1000u, sign_stopped);
    memset(code, 0, sizeof code); memset(line, 0, sizeof line); memset(verifier, 0, sizeof verifier);
  }
}

static void own_open(void);
static void two_open(void);
static int own_there(void), two_there(void);
const char *li_open(const char *id)
{
  pl_lock();
  if (st_eq(id, "local")) { if (!own_there()) return go("There is no such game."); g_seek.on = 0; own_open(); return go(0); }
  if (st_eq(id, "two")) { if (!two_there()) return go("There is no such game."); g_seek.on = 0; if (g.kind != K_PLAY || !g.two || g.over) two_open(); return go(0); }
  LOGGED_IN;
  if (!good_id(id)) return go("There is no such game.");
  g_seek.on = 0;
  if (g.kind != K_PLAY || !st_eq(g.id, id)) board_clear(K_PLAY, id);
  return go(0);
}

const char *li_seek(int minutes, int inc, int rated)
{
  pl_lock();
  LOGGED_IN;
  if (minutes * 60 + inc * 40 < 480 || minutes > 180 || inc < 0 || inc > 180) return go("Against people Lichess lets apps play from 8 minutes on.");
  board_clear(K_NONE, "");
  g_seek.minutes = minutes; g_seek.inc = inc; g_seek.rated = rated; g_seek.since = pl_ticks(); g_seek.gen++; g_seek.on = 1;
  return go(0);
}
const char *li_seek_stop(void) { pl_lock(); g_seek.on = 0; return go(0); }

const char *li_ai(int level, int minutes, int inc, const char *colour)
{
  char b[160];
  pl_lock();
  LOGGED_IN;
  if (level < 1 || level > 8 || minutes < 0 || minutes > 180 || inc < 0 || inc > 60 || !(st_eq(colour, "white") || st_eq(colour, "black") || st_eq(colour, "random"))) return go("That game is not possible.");
  g_ai.level = level; g_ai.minutes = minutes; g_ai.inc = inc;
  st_fmt(b, sizeof b, "level=%d&color=%s", level, colour);
  if (minutes) st_fmt(b + st_len(b), (u32)sizeof b - st_len(b), "&clock.limit=%d&clock.increment=%d", minutes * 60, inc);
  return go(enqueue(J_AI, "POST", "/api/challenge/ai", b));
}

/* ---- games that need no Lichess: against the computer in the car, and two people at this screen ----------------------- */

typedef struct { int level, black; u32 initial, inc, left[2]; char moves[PLIES_MAX * 6]; } own_game;      /* level 0: there is none; the times only with two people, ms */
static own_game g_own, g_two;                         /* the unfinished ones; each is kept by itself */
static int g_two_runs;                                /* the clock is running */

static void own_path(char *p, u32 cap, own_game *o) { st_fmt(p, cap, "%s\\%s", g_data, o == &g_two ? "two.txt" : "game.txt"); }
static void own_save(own_game *o)
{
  char p[340], h[80];
  st_buf b;
  own_path(p, sizeof p, o);
  if (!o->level) { pl_delete(p); return; }
  sb_init(&b);
  if (o == &g_two) st_fmt(h, sizeof h, "%u %u %u %u ", o->initial, o->inc, o->left[0], o->left[1]); else st_fmt(h, sizeof h, "%d %c ", o->level, o->black ? 'b' : 'w');
  sb_str(&b, h); sb_str(&b, o->moves);
  if (!b.failed) pl_write_all(p, b.p, b.len);
  sb_free(&b);
}
static void own_load(void)
{
  char p[340], *t, *s;
  u32 v[4], i;
  own_path(p, sizeof p, &g_own);
  t = pl_read_all(p, 0, sizeof g_own.moves);
  if (t && t[0] >= '1' && t[0] <= '8' && t[1] == ' ' && (t[2] == 'w' || t[2] == 'b') && t[3] == ' ') { g_own.level = t[0] - '0'; g_own.black = t[2] == 'b'; st_copy(g_own.moves, sizeof g_own.moves, t + 4); }
  pl_free(t);
  own_path(p, sizeof p, &g_two);
  s = t = pl_read_all(p, 0, sizeof g_two);
  for (i = 0; s && i < 4; i++) {
    if (!st_isdigit(*s)) break;
    for (v[i] = 0; st_isdigit(*s); s++) v[i] = v[i] * 10u + (u32)(*s - '0');
    if (*s++ != ' ') break;
  }
  if (s && i == 4 && v[0] <= 10800000u && v[1] <= 180000u && (!v[0] || (v[2] && v[3]))) { g_two.level = 1; g_two.initial = v[0]; g_two.inc = v[1]; g_two.left[0] = v[2]; g_two.left[1] = v[3]; st_copy(g_two.moves, sizeof g_two.moves, s); }
  pl_free(t);
}

static int same_place(const chess_pos *a, const chess_pos *b)
{
  int i;
  if (a->black != b->black || a->castle != b->castle) return 0;
  for (i = 0; i < 64; i++) if (a->b[i] != b->b[i]) return 0;
  return 1;
}

/* after each move: the board anew from the text of the moves, is it over, what is kept */
static void own_update(own_game *o)
{
  chess_move all[CHESS_MOVES_MAX];
  chess_pos p;
  u32 i, calm = 0, times = 1;
  int s, others = 0;
  take_moves(o->moves);
  if (g.foreign) {                                     /* a spoilt file: what can be read of it is played on */
    g.foreign = 0; o->moves[0] = 0;
    for (i = 0; i < g.n; i++) { char u[6]; chess_uci_text(u, g.mv[i]); if (i) st_cat(o->moves, sizeof o->moves, " "); st_cat(o->moves, sizeof o->moves, u); }
  }
  g.loaded = 1; g.net = NET_OK; g.winner = -1; st_copy(g.status, sizeof g.status, "started");
  for (p = g.start, i = 0; i < g.n; i++) {
    char c = p.b[MV_FROM(g.mv[i])];
    if (same_place(&p, &g.pos)) times++;
    calm = (c | 32) == 'p' || p.b[MV_TO(g.mv[i])] ? 0 : calm + 1;
    chess_make(&p, g.mv[i]);
  }
  for (s = 0, i = 0; s < 64; s++) if (g.pos.b[s] && (g.pos.b[s] | 32) != 'k') { char k = (char)(g.pos.b[s] | 32); i++; if (k != 'n' && k != 'b') others = 1; }
  if (!chess_legal(&g.pos, all)) { int mate = chess_check(&g.pos) >= 0; g.winner = mate ? !g.pos.black : -1; st_copy(g.status, sizeof g.status, mate ? "mate" : "stalemate"); g.over = 1; }
  else if (times >= 3 || calm >= 100 || (!others && i < 2) || g.n >= PLIES_MAX - 2) { st_copy(g.status, sizeof g.status, times >= 3 ? "repetition" : calm >= 100 ? "fifty" : "draw"); g.over = 1; }
  if (g.two) { g.me = g.pos.black; if (!g.over && g_rotate) g.below = g.pos.black; g.clock_at = pl_ticks(); }
  if (g.over) o->level = 0;
  own_save(o); tile(); changed();
}

static void own_open(void)
{
  int level = g_own.level;
  board_clear(K_PLAY, "local");
  g.local = level; g.me = g.below = g_own.black;
  g.who[!g.me].ai = (u32)level; st_copy(g.who[!g.me].name, sizeof g.who[0].name, "Offline computer");
  st_copy(g.who[g.me].name, sizeof g.who[0].name, g_name[0] ? g_name : "You");
  own_update(&g_own);
}

static void two_open(void)
{
  board_clear(K_PLAY, "two");
  g.two = 1; g.clocked = g_two.initial != 0; g.initial = g_two.initial; g.inc = g_two.inc;
  g.clock[0] = g_two.left[0]; g.clock[1] = g_two.left[1]; g_two_runs = 0;
  st_copy(g.who[0].name, sizeof g.who[0].name, "White"); st_copy(g.who[1].name, sizeof g.who[1].name, "Black");
  own_update(&g_two);
}

/* another board, or none, is about to be shown: the times are kept as they are */
static void two_leave(void)
{
  if (g.kind != K_PLAY || !g.two || g.over || !g.clocked) return;
  g_two.left[0] = g.clock[0]; g_two.left[1] = g.clock[1];
  own_save(&g_two);
}

static void two_end(const char *status, int winner)
{
  g.over = 1; g.winner = winner; st_copy(g.status, sizeof g.status, status);
  g_two.level = 0; own_save(&g_two); tile(); changed();
}

/* the clock of two people: from the second move on, as on Lichess, and only while the board is on the screen */
static void two_tick(void)
{
  static u32 kept;
  u32 now = pl_ticks(), d;
  int c = g.pos.black, s, bare = 1;
  if (g.kind != K_PLAY || !g.two || !g.loaded || g.over || !g.clocked) return;
  if (g.n < 2 || !seen(2500)) { if (g_two_runs) { g_two_runs = 0; two_leave(); changed(); } g.clock_at = now; return; }
  if (!g_two_runs) { g_two_runs = 1; g.clock_at = kept = now; changed(); return; }
  d = now - g.clock_at; g.clock_at = now;
  if (d < g.clock[c]) { g.clock[c] -= d; if (now - kept > 15000u) { kept = now; two_leave(); } return; }
  g.clock[c] = 0;
  for (s = 0; s < 64; s++) if (g.pos.b[s] && (g.pos.b[s] >= 'a') != c && (g.pos.b[s] | 32) != 'k') bare = 0;
  two_end("outoftime", bare ? -1 : !c);                /* a king alone does not win */
}

static void own_add(chess_move m)
{
  own_game *o = g.two ? &g_two : &g_own;
  char u[6];
  chess_uci_text(u, m);
  if (o->moves[0]) st_cat(o->moves, sizeof o->moves, " ");
  st_cat(o->moves, sizeof o->moves, u);
  if (g.two && g.clocked) {
    two_tick();
    if (g.over) return;                                /* too late */
    if (g_two_runs) g.clock[g.pos.black] += g.inc;
    g_two.left[0] = g.clock[0]; g_two.left[1] = g.clock[1];
  }
  own_update(o);
}

const char *li_two(int minutes, int inc)
{
  pl_lock();
  if (minutes < 0 || minutes > 180 || inc < 0 || inc > 180) return go("That game is not possible.");
  g_seek.on = 0; g.two = 0;                            /* the one before is given up */
  g_two.level = 1; g_two.moves[0] = 0;
  g_two.initial = g_two.left[0] = g_two.left[1] = (u32)minutes * 60000u; g_two.inc = minutes ? (u32)inc * 1000u : 0;
  two_open();
  return go(0);
}

static const char *two_act(const char *w)
{
  u32 n = g.n, i;
  if (st_eq(w, "again")) { if (!g.over) return go("The game is not over yet."); i = g_two.initial / 60000u; n = g_two.inc / 1000u; pl_unlock(); return li_two((int)i, (int)n); }
  if (g.over) return go("The game is over.");
  if (st_eq(w, "back")) {
    two_tick();
    if (g.over) return go("The game is over.");
    if (!n--) return go("There is no move to take back.");
    g_two.left[0] = g.clock[0]; g_two.left[1] = g.clock[1];
    for (i = 0; n && g_two.moves[i]; i++) if (g_two.moves[i] == ' ' && !--n) break;
    g_two.moves[i] = 0;
    own_update(&g_two);
  } else if (st_eq(w, "draw")) two_end("agreed", -1);
  else if (st_eq(w, "resign")) two_end("resign", !g.pos.black);
  else if (st_eq(w, "abort")) two_end("aborted", -1);
  else return go("Unknown action.");
  return go(0);
}

const char *li_local(int level, const char *colour)
{
  u32 r;
  pl_lock();
  if (level < 1 || level > 8) return go("That game is not possible.");
  pl_random((u8 *)&r, sizeof r);
  g_seek.on = 0;
  g_own.level = level; g_own.moves[0] = 0;
  g_own.black = st_eq(colour, "black") || (!st_eq(colour, "white") && (r & 1));
  own_open();
  return go(0);
}

static const char *own_act(const char *w)
{
  if (g.two) return two_act(w);
  if (st_eq(w, "again")) { int l = g.local, b = !g.me; if (!g.over) return go("The game is not over yet."); g_own.level = l; g_own.moves[0] = 0; g_own.black = b; own_open(); return go(0); }
  if (g.over) return go("The game is over.");
  if (st_eq(w, "back")) {
    u32 n = g.n, i;
    if (g.pos.black == g.me) n = n >= 2 ? n - 2 : 0; else if (n) n--;       /* up to one's own last move */
    if (n == g.n || (n % 2 == 1) != g.me) return go("There is no move to take back.");
    g_gen++;                                           /* what the computer is thinking about is no longer on the board */
    for (i = 0; n && g_own.moves[i]; i++) if (g_own.moves[i] == ' ' && !--n) break;
    g_own.moves[i] = 0;
    own_update(&g_own);
    return go(0);
  }
  if (st_eq(w, "resign") || st_eq(w, "abort")) {
    g_gen++; g.over = 1; g.winner = st_eq(w, "abort") ? -1 : !g.me;
    st_copy(g.status, sizeof g.status, st_eq(w, "abort") ? "aborted" : "resign");
    g_own.level = 0; own_save(&g_own); tile();
    return go(0);
  }
  return go("The computer plays on.");
}

static int own_there(void) { return g_own.level != 0; }
static int two_there(void) { return g_two.level != 0; }

static u32 g_think_gen;
static int think_stopped(void) { return g_think_gen != g_gen; }
static void computer_thread(void *arg)
{
  chess_pos *past = pl_alloc(PLIES_MAX * sizeof *past), p;
  (void)arg;
  if (!past) return;
  for (;;) {
    u32 n = 0, i, t0;
    int level = 0;
    chess_move m;
    pl_lock();
    two_tick();
    if (g.kind == K_PLAY && g.local && g.loaded && !g.over && g.pos.black != g.me) {
      level = g.local; g_think_gen = g_gen;
      for (p = g.start, i = 0; i < g.n; i++) { past[n++] = p; chess_make(&p, g.mv[i]); }
      past[n++] = p;
    }
    pl_unlock();
    if (!level) { pl_sleep(50); continue; }
    t0 = pl_ticks();
    m = engine_move(&p, level, past, n, think_stopped);
    pl_log("computer, level %d: %u positions in %u ms", level, engine_nodes(), pl_ticks() - t0);
    while (pl_ticks() - t0 < 600u && !think_stopped()) pl_sleep(20);         /* so that one sees one's own move first */
    pl_lock();
    if (m && !think_stopped() && !g.over) own_add(m);
    pl_unlock();
  }
}

static const char *challenge(const char *user, int limit, int inc, int rated, const char *colour)
{
  char b[160], p[120];
  if (!good_id(user)) return "That is not a Lichess name.";
  if (st_ieq(user, g_me)) return "That is you.";
  if (limit + inc * 40 < 180) return "That is too short for a game in an app.";
  st_fmt(p, sizeof p, "/api/challenge/%s", user);
  st_fmt(b, sizeof b, "rated=%s&clock.limit=%d&clock.increment=%d&color=%s&variant=standard", rated ? "true" : "false", limit, inc, colour);
  st_copy(g_sent.id, sizeof g_sent.id, "?"); st_copy(g_sent.name, sizeof g_sent.name, user);
  return enqueue(J_CHALLENGE, "POST", p, b);
}
const char *li_challenge(const char *user, int minutes, int inc, int rated) { pl_lock(); LOGGED_IN; return go(challenge(user, minutes * 60, inc, rated, "random")); }

const char *li_answer(const char *id, int yes)
{
  char p[80];
  const char *r;
  pl_lock();
  LOGGED_IN;
  if (st_eq(id, "sent")) {
    if (!g_sent.id[0]) return go(0);
    st_fmt(p, sizeof p, "/api/challenge/%s/cancel", g_sent.id);
    r = g_sent.id[0] == '?' ? 0 : enqueue(J_ACT, "POST", p, 0);
    g_sent.id[0] = 0;
    return go(r);
  }
  if (!good_id(id)) return go("There is no such challenge.");
  st_fmt(p, sizeof p, "/api/challenge/%s/%s", id, yes ? "accept" : "decline");
  r = enqueue(yes ? J_ACCEPT : J_ACT, "POST", p, 0);
  if (!r) { st_copy(g_jobs[g_njobs - 1].id, 16, id); drop_call(id); }
  return go(r);
}

const char *li_move(const char *u)
{
  chess_move m;
  char p[100], t[6];
  const char *r;
  pl_lock();
  if (!g.loaded || g.over || g.me < 0 || g.pos.black != g.me || g.pending || g.foreign) return go("It is not your move.");
  if (!(m = chess_uci(&g.pos, u, st_len(u)))) return go("That move is not possible.");
  if (g.local || g.two) { own_add(m); return go(0); }
  chess_uci_text(t, m);
  if (g.kind == K_PUZZLE) {
    char s[10];
    if (g.reply_at || g.pstate == P_SHOWN) return go("One moment.");
    chess_san(s, &g.pos, m);
    if (st_eq(t, g.solution[g.step]) || s[st_len(s) - 1] == '#') {
      if (s[st_len(s) - 1] == '#') g.steps = g.step + 1;
      g.pstate = P_PLAY;
      puzzle_step(m);
      if (!g.over) g.reply_at = (pl_ticks() + 600u) | 1u;
    } else { g.pstate = P_WRONG; g.helped = 1; }
    return go(0);
  }
  if (g.kind != K_PLAY) return go("It is not your move.");
  st_fmt(p, sizeof p, "/api/board/game/%s/move/%s", g.id, t);
  g.pending = m; g.pending_n = g.n;
  r = enqueue(J_MOVE, "POST", p, 0);
  if (r) g.pending = 0;
  tile();
  return go(r);
}

const char *li_act(const char *w)
{
  char p[100];
  const char *path = st_eq(w, "resign") ? "resign" : st_eq(w, "abort") ? "abort" : st_eq(w, "draw") ? "draw/yes" : st_eq(w, "nodraw") ? "draw/no"
    : st_eq(w, "back") ? "takeback/yes" : st_eq(w, "noback") ? "takeback/no" : st_eq(w, "claim") ? "claim-victory" : 0;
  pl_lock();
  if (g.kind == K_PLAY && (g.local || g.two)) return own_act(w);
  LOGGED_IN;
  if (g.kind != K_PLAY || !g.loaded || g.me < 0) return go("There is no game.");
  if (path) {
    if (g.over) return go("The game is over.");
    st_fmt(p, sizeof p, "/api/board/game/%s/%s", g.id, path);
    return go(enqueue(J_ACT, "POST", p, 0));
  }
  if (st_eq(w, "again") || st_eq(w, "rematch")) {
    player *o = &g.who[!g.me];
    int limit = (int)(g.initial / 1000u), inc = (int)(g.inc / 1000u), rated = g.rated;
    const char *colour = g.me ? "white" : "black";
    if (!g.over) return go("The game is not over yet.");
    if (o->ai) { int level = (int)o->ai, m = g.clocked ? limit / 60 : 0; pl_unlock(); return li_ai(level, m, inc, colour); }
    if (st_eq(w, "again")) { pl_unlock(); return li_seek(limit / 60 >= 8 ? limit / 60 : 10, inc, rated); }
    if (!g.clocked) return go("A rematch without a clock is only possible on Lichess itself.");
    return go(challenge(o->id, limit, inc, rated, colour));
  }
  return go("Unknown action.");
}

const char *li_tv(void) { pl_lock(); g_seek.on = 0; board_clear(K_TV, ""); return go(0); }

const char *li_puzzle(const char *d)
{
  static const char *const ALL[5] = { "easiest", "easier", "normal", "harder", "hardest" };
  char p[100];
  int i;
  pl_lock();
  for (i = 0; i < 5; i++) if (st_eq(d, ALL[i])) st_copy(g_diff, sizeof g_diff, d);
  board_clear(K_PUZZLE, "");
  st_fmt(p, sizeof p, "/api/puzzle/next?difficulty=%s", g_diff);
  return go(enqueue(J_PUZZLE, "GET", p, 0));
}

const char *li_puzzle_help(int all)
{
  pl_lock();
  if (g.kind != K_PUZZLE || !g.loaded || g.over) return go(0);
  g.helped = 1;
  if (all) { g.pstate = P_SHOWN; g.reply_at = (pl_ticks() + 300u) | 1u; }
  else g.hint = (g.solution[g.step][1] - '1') * 8 + g.solution[g.step][0] - 'a';
  return go(0);
}

static void settings(int save)
{
  char p[340], *t;
  st_fmt(p, sizeof p, "%s\\settings.txt", g_data);
  if (save) { char s[40]; st_fmt(s, sizeof s, "confirm=%d\r\nrotate=%d\r\n", g_confirm, g_rotate); pl_write_all(p, s, st_len(s)); return; }
  t = pl_read_all(p, 0, 2000);
  g_confirm = t && st_find(t, "confirm=1") != 0;
  g_rotate = !t || !st_find(t, "rotate=0");
  pl_free(t);
}

const char *li_set(const char *k, const char *v)
{
  pl_lock();
  if (st_eq(k, "confirm")) g_confirm = st_eq(v, "1");
  else if (st_eq(k, "rotate")) { g_rotate = st_eq(v, "1"); if (g.two && !g.over && g_rotate) g.below = g.pos.black; }
  else return go("Unknown setting.");
  settings(1);
  return go(0);
}

/* ---- for the screen, as JSON ------------------------------------------------------------------------------------------ */

static void square(st_buf *b, int s) { char t[3] = { 0 }; if (s >= 0) { t[0] = (char)('a' + (s & 7)); t[1] = (char)('1' + (s >> 3)); } sb_json(b, t); }
static void text(st_buf *b, const char *key, const char *v) { sb_fmt(b, ",\"%s\":", key); sb_json(b, v); }
static const char *yes(int v) { return v ? "true" : "false"; }
static const char *colour(int c) { return c == 0 ? "w" : c == 1 ? "b" : ""; }

static void player_json(st_buf *b, const char *key, player *p)
{
  sb_fmt(b, ",\"%s\":{\"rating\":%u,\"unsure\":%s,\"ai\":%u", key, p->rating, yes(p->unsure), p->ai);
  text(b, "name", p->name); text(b, "title", p->title); sb_str(b, "}");
}

static void game_json(st_buf *b)
{
  static const char *const KIND[4] = { "", "play", "tv", "puzzle" }, *const NET[3] = { "wait", "ok", "lost" }, *const PST[4] = { "play", "wrong", "solved", "shown" };
  chess_pos p = g.pos;
  chess_move all[CHESS_MOVES_MAX];
  char t[66], u[6];
  int i, n, turn;
  u32 left;
  if (g.pending) chess_make(&p, g.pending);
  turn = p.black;
  sb_fmt(b, "{\"kind\":\"%s\",\"net\":\"%s\",\"loaded\":%s,\"over\":%s,\"rated\":%s,\"clock\":%s,\"inc\":%u,\"foreign\":%s,\"local\":%s,\"two\":%s,\"pending\":%s", KIND[g.kind], NET[g.net], yes(g.loaded), yes(g.over), yes(g.rated), yes(g.clocked), g.inc / 1000u, yes(g.foreign), yes(g.local), yes(g.two), yes(g.pending != 0));
  text(b, "id", g.id); text(b, "speed", g.speed); text(b, "variant", g.variant); text(b, "status", g.status);
  chess_board(t, &p); text(b, "board", t);
  if (g.pending) chess_uci_text(u, g.pending); else st_copy(u, sizeof u, g.last);
  text(b, "last", u);
  sb_str(b, ",\"check\":"); square(b, chess_check(&p));
  sb_fmt(b, ",\"turn\":\"%s\",\"me\":\"%s\",\"below\":\"%s\",\"winner\":\"%s\",\"ply\":%u", colour(turn), colour(g.me), colour(g.below), colour(g.winner), g.n + (g.pending != 0));
  sb_str(b, ",\"legal\":[");
  if (g.loaded && !g.over && !g.pending && !g.foreign && g.me == turn && (g.kind == K_PLAY || (g.kind == K_PUZZLE && !g.reply_at && g.pstate != P_SHOWN)))
    for (i = 0, n = chess_legal(&p, all); i < n; i++) { chess_uci_text(u, all[i]); sb_fmt(b, i ? ",\"%s\"" : "\"%s\"", u); }
  sb_str(b, "],\"san\":[");
  for (i = 0; i < (int)g.n; i++) sb_fmt(b, i ? ",\"%s\"" : "\"%s\"", g.san[i]);
  if (g.pending) { char s[10]; chess_san(s, &g.pos, g.pending); sb_fmt(b, g.n ? ",\"%s\"" : "\"%s\"", s); }
  sb_str(b, "]");
  player_json(b, "white", &g.who[0]); player_json(b, "black", &g.who[1]);
  sb_fmt(b, ",\"w\":%u,\"b\":%u,\"age\":%u,\"run\":\"%s\"", g.clock[0], g.clock[1], pl_ticks() - g.clock_at, !g.clocked || g.over || g.pending || !g.loaded || (g.kind == K_PLAY && g.n < 2) || (g.two && !g_two_runs) ? "" : colour(turn));
  n = g.me >= 0 ? g.me : 0;
  sb_fmt(b, ",\"draw\":\"%s\",\"back\":\"%s\",\"abort\":%s", g.draw[n] ? "me" : g.draw[!n] ? "they" : "", g.back[n] ? "me" : g.back[!n] ? "they" : "", yes(g.kind == K_PLAY && !g.over && g.n < 2));
  left = (pl_ticks() - g.gone_at) / 1000u;
  if (g.gone) sb_fmt(b, ",\"gone\":%u", g.gone_s > left ? g.gone_s - left : 0u); else sb_str(b, ",\"gone\":-1");
  if (g.has_diff) sb_fmt(b, ",\"diff\":%d", g.diff); else sb_str(b, ",\"diff\":null");
  if (g.kind == K_PUZZLE) {
    sb_fmt(b, ",\"puzzle\":{\"state\":\"%s\",\"rating\":%u,\"helped\":%s,\"level\":\"%s\",\"hint\":", PST[g.pstate], g.prating, yes(g.helped), g_diff); square(b, g.hint);
    text(b, "themes", g.themes); sb_str(b, "}");
  }
  sb_str(b, "}");
}

void li_state_json(st_buf *b, u32 rev)
{
  u32 i;
  pl_lock();
  g_seen = pl_ticks() | 1u;
  if (rev == g_rev) { sb_fmt(b, "{\"same\":true,\"rev\":%u}", g_rev); pl_unlock(); return; }
  sb_fmt(b, "{\"rev\":%u,\"version\":\"" ST_VERSION "\",\"user\":", g_rev);
  if (g_me[0]) { sb_fmt(b, "{\"rapid\":%u,\"classical\":%u,\"blitz\":%u,\"puzzle\":%u", g_perf[0], g_perf[1], g_perf[2], g_perf[3]); text(b, "name", g_name); sb_str(b, "}"); } else sb_str(b, "null");
  sb_fmt(b, ",\"saved\":%s,\"loginBusy\":%s,\"live\":%s,\"confirm\":%s,\"rotate\":%s,\"noteN\":%u", yes(g_token[0] != 0), yes(g_login_busy), yes(g_events_up), yes(g_confirm), yes(g_rotate), g_note_n);
  text(b, "loginError", g_login_error); text(b, "error", g_error); text(b, "note", g_note);
  if (g_sign.state) { static const char *const N[] = { "", "wait", "check", "failed" }; sb_fmt(b, ",\"signin\":{\"state\":\"%s\",\"size\":%d", N[g_sign.state], g_sign.size); text(b, "why", g_sign.why); text(b, "qr", g_sign.qr); sb_str(b, "}"); }
  else sb_str(b, ",\"signin\":null");
  sb_str(b, ",\"games\":[");
  if (g_own.level) {
    u32 half = 0;
    for (i = 0; g_own.moves[i]; i++) if (!i || g_own.moves[i] == ' ') half++;
    sb_fmt(b, "{\"rating\":0,\"ai\":%d,\"black\":%s,\"myTurn\":%s,\"clocked\":false,\"left\":0,\"id\":\"local\",\"speed\":\"\",\"name\":\"Offline computer\"}", g_own.level, yes(g_own.black), yes((half & 1) == (u32)g_own.black));
  }
  if (g_two.level) {
    u32 half = 0;
    for (i = 0; g_two.moves[i]; i++) if (!i || g_two.moves[i] == ' ') half++;
    sb_fmt(b, "%s{\"rating\":0,\"ai\":0,\"black\":%s,\"myTurn\":true,\"clocked\":%s,\"left\":0,\"id\":\"two\",\"speed\":\"\",\"name\":\"1v1\"}", g_own.level ? "," : "", yes(half & 1), yes(g_two.initial != 0));
  }
  for (i = 0; i < g_ngames; i++) {
    listed *l = &g_games[i];
    sb_fmt(b, "%s{\"rating\":%u,\"ai\":%u,\"black\":%s,\"myTurn\":%s,\"clocked\":%s,\"left\":%u", i || g_own.level || g_two.level ? "," : "", l->rating, l->ai, yes(l->black), yes(l->my_turn), yes(l->clocked), l->left);
    text(b, "id", l->id); text(b, "name", l->opp); text(b, "speed", l->speed); sb_str(b, "}");
  }
  sb_str(b, "],\"calls\":[");
  for (i = 0; i < g_ncalls; i++) {
    call *k = &g_calls[i];
    sb_fmt(b, "%s{\"rating\":%u,\"rated\":%s,\"playable\":%s", i ? "," : "", k->rating, yes(k->rated), yes(k->playable));
    text(b, "id", k->id); text(b, "name", k->name); text(b, "speed", k->speed); text(b, "clock", k->clock); sb_str(b, "}");
  }
  sb_str(b, "],\"seek\":");
  if (g_seek.on) sb_fmt(b, "{\"minutes\":%d,\"inc\":%d,\"rated\":%s,\"age\":%u}", g_seek.minutes, g_seek.inc, yes(g_seek.rated), (pl_ticks() - g_seek.since) / 1000u); else sb_str(b, "null");
  sb_str(b, ",\"sent\":"); if (g_sent.id[0]) sb_json(b, g_sent.name); else sb_str(b, "null");
  sb_str(b, ",\"g\":"); if (g.kind) game_json(b); else sb_str(b, "null");
  sb_str(b, "}");
  pl_unlock();
}

void li_at_json(st_buf *b, u32 ply)
{
  chess_pos p;
  char t[66], u[6] = "";
  u32 i;
  pl_lock();
  p = g.start;
  if (ply > g.n) ply = g.n;
  for (i = 0; i < ply; i++) { chess_uci_text(u, g.mv[i]); chess_make(&p, g.mv[i]); }
  chess_board(t, &p);
  sb_fmt(b, "{\"ply\":%u", ply); text(b, "board", t); text(b, "last", u); sb_str(b, ",\"check\":"); square(b, chess_check(&p)); sb_str(b, "}");
  pl_unlock();
}

void li_start(void)
{
  char p[340], *t;
  settings(0);
  own_load();
  token_path(p, sizeof p);
  t = pl_read_all(p, 0, sizeof g_token - 1);
  if (t && *t) { st_copy(g_token, sizeof g_token, t); enqueue(J_ACCOUNT, "GET", "/api/account", 0); pl_log("a login is saved"); }
  pl_free(t);
  board_clear(K_NONE, "");
  if (pl_allow_out(1)) pl_log("no firewall rules");
  if (pl_thread(worker_thread, 0) || pl_thread(stream_thread, 0) || pl_thread(events_thread, 0) || pl_thread(seek_thread, 0) || pl_thread(computer_thread, 0) || pl_thread(signin_thread, 0)) pl_log("a thread could not be started");
}
