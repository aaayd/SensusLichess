/* client.c - HTTPS to Lichess on BearSSL (the connection as in Weather and Remote Logger, which work in the car).
 *
 * Several connections at a time: Lichess sends moves over answers that never end, one line for each event and an empty
 * line now and then to show that it is still there. Certificates are checked against cacert.pem and the host's name. */
#include "util/util.h"
#include "platform/platform.h"
#include "net/net.h"
#include "net/roots.h"

#define CONNECT_TIMEOUT 15000u

static char g_host[128] = "lichess.org";
static u16 g_port = 443;
static int g_plain;
static volatile int g_permit_busy;

void hc_server(const char *t)
{
  u32 i, port = 0;
  if (!t || !st_starts(t, "http://127.0.0.1:")) return;      /* without TLS only on the same PC */
  for (i = 17; st_isdigit(t[i]); i++) port = port * 10 + (u32)(t[i] - '0');
  st_copy(g_host, sizeof g_host, "127.0.0.1"); g_port = (u16)port; g_plain = 1;
}

void hc_init(hc *c, u32 patience, int (*stopped)(void))
{
  memset(c, 0, sizeof *c);
  c->sock = -1; c->patience = patience; c->stopped = stopped;
}

void hc_close(hc *c)
{
  if (c->sock >= 0) pl_closesock(c->sock);
  pl_free(c->sc); pl_free(c->xc); pl_free(c->iobuf);
  c->sock = -1; c->sc = 0; c->xc = 0; c->iobuf = 0; c->pos = c->len = 0; c->used = 0;
}

static const char *host_of(hc *c) { return c->host && !g_plain ? c->host : g_host; }
static int halted(hc *c) { return c->stopped && c->stopped(); }

static int low_read(void *ctx, unsigned char *buf, size_t len)
{
  hc *c = ctx;
  int r;
  do r = halted(c) ? -1 : pl_recv(c->sock, buf, (u32)len, 250);
  while (r == -2 && pl_ticks() - c->heard < c->patience);
  if (r > 0) { u32 now = pl_ticks(); if (now - c->heard > c->gap) c->gap = now - c->heard; c->heard = now; }
  return r > 0 ? r : -1;
}

static int low_write(void *ctx, const unsigned char *buf, size_t len) { return pl_send(((hc *)ctx)->sock, buf, (u32)len) ? -1 : (int)len; }

static int broken(hc *c, const char *when)
{
  int e = c->sc ? br_ssl_engine_last_error(&c->sc->eng) : 0;
  const char *t = e == BR_ERR_X509_EXPIRED ? "the certificate is not valid at the time of the unit's clock" : e == BR_ERR_X509_NOT_TRUSTED ? "the certificate is from an authority this app does not know"
    : e == BR_ERR_X509_BAD_SERVER_NAME ? "the certificate is for another host" : e == 0 || e == BR_ERR_IO ? (pl_ticks() - c->heard >= c->patience ? "no answer" : "the connection was lost") : "the secure connection failed";
  st_fmt(c->err, sizeof c->err, "%s: %s (TLS %d)", when, halted(c) ? "stopped" : t, e);
  hc_close(c);
  return -1;
}

static int open_it(hc *c)
{
  u8 seed[32];
  u32 days, secs, t0 = pl_ticks();
  char why[160] = "", permit[160] = "";
  int refused;
  while (__atomic_exchange_n(&g_permit_busy, 1, __ATOMIC_ACQUIRE)) { if (halted(c)) { st_copy(c->err, sizeof c->err, "stopped"); return -1; } pl_sleep(30); }
  refused = permit_acquire(host_of(c), permit, sizeof permit);   /* refused: try all the same, the firewall rules may do */
  __atomic_store_n(&g_permit_busy, 0, __ATOMIC_RELEASE);
  c->sock = pl_connect(host_of(c), g_port, CONNECT_TIMEOUT, why, sizeof why);
  if (c->sock < 0) { st_fmt(c->err, sizeof c->err, refused ? "%s; network permit: %s" : "%s", why, permit); return -1; }
  c->heard = pl_ticks();
  if (g_plain) return 0;
  if (!g_ntas) { hc_close(c); st_copy(c->err, sizeof c->err, "no trusted certificate roots are loaded (cacert.pem)"); return -1; }
  c->sc = pl_alloc(sizeof *c->sc); c->xc = pl_alloc(sizeof *c->xc); c->iobuf = pl_alloc(BR_SSL_BUFSIZE_BIDI);
  if (!c->sc || !c->xc || !c->iobuf) { hc_close(c); st_copy(c->err, sizeof c->err, "out of memory"); return -1; }
  br_ssl_client_init_full(c->sc, c->xc, g_tas, g_ntas);
  br_ssl_engine_set_versions(&c->sc->eng, BR_TLS12, BR_TLS12);
  pl_now(&days, &secs);
  br_x509_minimal_set_time(c->xc, days, secs);
  br_ssl_engine_set_buffer(&c->sc->eng, c->iobuf, BR_SSL_BUFSIZE_BIDI, 1);
  pl_random(seed, sizeof seed);
  br_ssl_engine_inject_entropy(&c->sc->eng, seed, sizeof seed);
  if (!br_ssl_client_reset(c->sc, host_of(c), 0)) return broken(c, "TLS could not start");
  br_sslio_init(&c->io, &c->sc->eng, low_read, c, low_write, c);
  if (br_sslio_flush(&c->io) < 0 || !(br_ssl_engine_current_state(&c->sc->eng) & BR_SSL_SENDAPP)) return broken(c, "handshake");
  pl_log("secure connection made in %u ms", pl_ticks() - t0);
  return 0;
}

static int rd_byte(hc *c)
{
  if (c->pos >= c->len) {
    int n = c->sc ? br_sslio_read(&c->io, c->in, sizeof c->in) : low_read(c, c->in, sizeof c->in);
    if (n <= 0) return -1;
    c->pos = 0; c->len = (u32)n;
  }
  return c->in[c->pos++];
}

/* a line of the head, without its end; of one that is too long the start is kept */
static int rd_line(hc *c, char *out, u32 cap)
{
  u32 n = 0;
  for (;;) {
    int ch = rd_byte(c);
    if (ch < 0 || n > 65536u) return -1;
    if (ch == '\n') break;
    if (ch == '\r') continue;
    if (n + 1 < cap) out[n] = (char)ch;
    n++;
  }
  out[n < cap ? n : cap - 1] = 0;
  return (int)n;
}

static int send_it(hc *c, const char *method, const char *path, const char *token, const char *type, const char *body)
{
  st_buf b;
  int bad;
  sb_init(&b);
  sb_str(&b, method); sb_str(&b, " "); sb_str(&b, path); sb_str(&b, " HTTP/1.1\r\nHost: "); sb_str(&b, host_of(c));
  sb_str(&b, "\r\nUser-Agent: SensusLichess/" ST_VERSION "\r\nAccept: application/x-ndjson, application/json\r\n");
  if (token && *token) { sb_str(&b, "Authorization: Bearer "); sb_str(&b, token); sb_str(&b, "\r\n"); }
  if (body) { sb_str(&b, "Content-Type: "); sb_str(&b, type); sb_str(&b, "\r\n"); }
  if (!st_eq(method, "GET")) sb_fmt(&b, "Content-Length: %u\r\n", body ? st_len(body) : 0u);
  sb_str(&b, "\r\n");
  if (body) sb_str(&b, body);
  bad = b.failed || (c->sc ? br_sslio_write_all(&c->io, b.p, b.len) < 0 || br_sslio_flush(&c->io) < 0 : pl_send(c->sock, b.p, b.len));
  if (b.p) memset(b.p, 0, b.len);
  sb_free(&b);
  return bad;
}

static int head(hc *c, char *line, u32 cap)
{
  int n, have = 0;
  n = rd_line(c, line, cap);
  if (n < 12 || !st_starts(line, "HTTP/1.")) return -1;
  c->closing = line[7] == '0'; c->chunked = 0; c->left = 0; c->over = 0; c->first = 1; c->retry_after = 0;
  c->status = (u32)(line[9] - '0') * 100u + (u32)(line[10] - '0') * 10u + (u32)(line[11] - '0');
  for (;;) {
    char *v = line;
    n = rd_line(c, line, cap);
    if (n < 0) return -1;
    if (!n) break;
    while (*v && *v != ':') v++;
    if (!*v) continue;
    *v++ = 0;
    while (*v == ' ') v++;
    if (st_ieq(line, "Content-Length")) have = st_parse_u32(v, &c->left);
    else if (st_ieq(line, "Transfer-Encoding")) c->chunked = st_find(v, "chunked") != 0;
    else if (st_ieq(line, "Connection")) { if (st_ieq(v, "close")) c->closing = 1; }
    else if (st_ieq(line, "Retry-After")) { if (!st_parse_u32(v, &c->retry_after)) c->retry_after = 0; }
  }
  c->until_close = !c->chunked && !have && c->status != 204;
  return 0;
}

int hc_request(hc *c, const char *method, const char *path, const char *token, const char *type, const char *body)
{
  char *line = pl_alloc(1024);
  int again, rc = -1;
  if (!line) { st_copy(c->err, sizeof c->err, "out of memory"); return -1; }
  do {                                                 /* a connection kept from before may have ended meanwhile: then once more over a new one */
    again = c->sock >= 0 && c->used;
    c->status = 0;
    if (c->sock < 0 && open_it(c)) break;
    c->heard = pl_ticks(); c->gap = 0;
    if (!send_it(c, method, path, token, type, body) && !head(c, line, 1024)) { rc = 0; c->used++; break; }
    broken(c, "waiting for the answer");
  } while (again && !halted(c));
  pl_free(line);
  return rc;
}

/* the next byte of the answer itself, -1 at its end */
static int body_byte(hc *c)
{
  int ch;
  if (c->over) return -1;
  if (c->until_close) { if ((ch = rd_byte(c)) < 0) c->over = 1; return ch; }
  if (!c->left) {
    char t[32];
    u32 i, size = 0;
    if (!c->chunked) { c->over = 1; return -1; }
    if (!c->first && rd_line(c, t, sizeof t) != 0) return -1;
    c->first = 0;
    if (rd_line(c, t, sizeof t) < 1 || st_hexval(t[0]) < 0) return -1;
    for (i = 0; i < 7 && st_hexval(t[i]) >= 0; i++) size = size * 16u + (u32)st_hexval(t[i]);
    if (!size) { rd_line(c, t, sizeof t); c->over = 1; return -1; }
    c->left = size;
  }
  if ((ch = rd_byte(c)) >= 0) c->left--;
  return ch;
}

int hc_line(hc *c, char *out, u32 cap)
{
  u32 n = 0;
  for (;;) {
    int ch = body_byte(c);
    if (ch < 0) { if (c->over && n) break; if (!c->over) { broken(c, "reading"); } return -1; }
    if (ch == '\n') break;
    if (ch == '\r') continue;
    if (n + 1 < cap) out[n] = (char)ch;
    n++;
  }
  if (n >= cap) { pl_log("a line of %u bytes is longer than expected and is left out", n); n = 0; }
  out[n] = 0;
  return (int)n;
}

int hc_body(hc *c, st_buf *b, u32 most)
{
  int ch;
  while ((ch = body_byte(c)) >= 0) {
    char x = (char)ch;
    if (b->len >= most) { hc_close(c); st_copy(c->err, sizeof c->err, "the answer is too long"); return -1; }
    sb_add(b, &x, 1);
  }
  if (!c->over) return broken(c, "reading the answer");
  if (c->closing || c->until_close) hc_close(c);
  sb_add(b, "", 1);
  if (b->failed) { st_copy(c->err, sizeof c->err, "out of memory"); return -1; }
  b->len--;
  return 0;
}
