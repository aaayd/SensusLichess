/* prints the picture of each text given on the standard input; tests/test_qr.py compares them */
#include <stdio.h>
#include <string.h>
#include <stdlib.h>
#include "qr.h"
void *pl_alloc(unsigned n) { return calloc(1, n); }
void pl_free(void *p) { free(p); }
int main(void) { static char t[400], p[QR_TEXT_MAX]; while (fgets(t, sizeof t, stdin)) { t[strcspn(t, "\r\n")] = 0; printf("%d %s\n", qr_make(t, p, sizeof p), p); } return 0; }
