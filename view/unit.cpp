/* unit.cpp - gives the unit the text the service wants on the collapsed tile ("Your move"), through the block in core/link.h */
#include "view.h"
#include "../core/link.h"

static link_block *g_link;
static ChessAppShell *g_shell;

class TilePump : public QObject {
public:
  TilePump() : QObject(0) {}
  const QMetaObject *metaObject() const override { return qobject_meta_import; }   /* no signals or slots of its own */
protected:
  void timerEvent(QTimerEvent *) override
  {
    char text[64];
    wchar_t w[64];
    unsigned s = LINK_LOAD(g_link->tile_seq);
    if (s == seen || (s & 1)) return;
    for (int i = 0; i < 64; i++) text[i] = g_link->tile_text[i];
    if (LINK_LOAD(g_link->tile_seq) != s) return;         /* written meanwhile: the next time */
    text[63] = 0;
    seen = s;
    if (MultiByteToWideChar(65001, 0, text, -1, w, 64) <= 0) w[0] = 0;
    shell_tile(g_shell, w);
  }
private:
  unsigned seen = 0;
};

void unit_start(ChessAppShell *shell)
{
  g_shell = shell;
  HANDLE h = CreateFileMappingW(INVALID_HANDLE_VALUE, 0, PAGE_READWRITE, 0, sizeof(link_block), LINK_MAP);
  g_link = h ? (link_block *)MapViewOfFile(h, FILE_MAP_ALL_ACCESS, 0, 0, sizeof(link_block)) : 0;
  if (!g_link) { ihu_log(L"[chess] no shared memory with the service, error %u", GetLastError()); return; }
  TilePump *p = new (ihu_alloc(sizeof(TilePump) + 64)) TilePump();
  ihu_log(L"[chess] tile text, timer %d", p->startTimer(500, Qt::CoarseTimer));
}
