/* net.h - getting online: the network permit, and HTTPS connections to one server that can stay open */
#pragma once
#include "util/util.h"
#include "bearssl.h"

/* ---- the network permit, asked of the view (permit.c) --------------------- */
void permit_enable(int on);
int permit_acquire(const char *host, char *why, u32 whycap);   /* 0: connect now */
void permit_release(void);
int permit_view(void);                                /* the screen is running (always so on a PC) */

/* ---- connections (client.c) ------------------------------------------------- */
int http_load_roots(const char *pem_path);            /* number of trusted roots, <=0 on failure */
void hc_server(const char *test_server);              /* 0: lichess.org; "http://127.0.0.1:N" for the tests on a PC */

typedef struct {
  int sock;
  const char *host;                                   /* 0: lichess.org */
  br_ssl_client_context *sc;
  br_x509_minimal_context *xc;
  br_sslio_context io;
  u8 *iobuf;
  u8 in[2048];
  u32 pos, len;
  int chunked, first, until_close, closing;           /* the answer that is being read */
  u32 left;
  int over;                                           /* 1: read to its end */
  u32 used;                                           /* requests over this connection so far */
  u32 patience, heard;                                /* ms of silence that are allowed; when something last came */
  u32 gap;                                            /* the longest silence of this answer, ms */
  int (*stopped)(void);                               /* gives up soon once this says so; 0: never */
  u32 status, retry_after;
  char err[160];
} hc;

void hc_init(hc *c, u32 patience, int (*stopped)(void));
void hc_close(hc *c);
/* sends a request and reads the answer's head. 0: c->status holds the server's answer; -1: c->err. The token may be "" */
int hc_request(hc *c, const char *method, const char *path, const char *token, const char *type, const char *body);
int hc_line(hc *c, char *out, u32 cap);               /* the next line of the answer: its length; -1 it ended or broke off (c->over says which) */
int hc_body(hc *c, st_buf *b, u32 most);              /* all of the answer; the connection is kept if the server keeps it. 0 ok */
