/* view.h - what the files of the view process share */
#pragma once
#include <ihu/ihu.h>
#include "qt_min.h"

inline void *operator new(unsigned int, void *p) { return p; }

extern const QMetaObject *const qobject_meta_import __asm__("__imp_?staticMetaObject@QObject@@2UQMetaObject@@B");

/* shell.cpp */
class ChessAppShell;
ChessAppShell *shell_start(QQuickView *view);           /* before the QML is loaded */
void shell_qml_loaded(ChessAppShell *shell);            /* after it */
void shell_tile(ChessAppShell *shell, const wchar_t *text);      /* what the collapsed tile shows from now on; "" for the app's name */

/* network.cpp */
bool permit_start();                                 /* false: the service cannot ask this view for the network */
void permit_stop();

/* unit.cpp */
void unit_start(ChessAppShell *shell);

/* stick_logs.cpp */
void logs_to_stick();                                /* the two logs, to a stick that has a folder "Lichess-logs" */
DWORD helper(void *);                                /* thread: starts the service */
extern wchar_t g_base[260];                          /* the package folder, "\\HDD3\\Qt\\0x000000D9\\" */
