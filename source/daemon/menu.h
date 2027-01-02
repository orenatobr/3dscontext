/** @file menu.h
 *  The context menu session of the service: read HOME's layout, show the menu (core/ovmenu), run what it asks.
 */
#ifndef CTX_DAEMON_MENU_H
#define CTX_DAEMON_MENU_H

#include <stdbool.h>

#include "overlay.h"

/** Run the menu on the open overlay until it is closed or nobody touches a key for a while. HOME is frozen the
 *  whole time. When a restart of the console is accepted this waits for it and does not come back in time. */
void menu_session(Overlay *ov, bool app_loaded);

#endif
