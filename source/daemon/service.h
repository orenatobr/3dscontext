/** @file service.h
 *  What the menu needs to ask of the service's main loop. */
#ifndef CTX_DAEMON_SERVICE_H
#define CTX_DAEMON_SERVICE_H

#include <stdbool.h>

/** True once the system has told the service to stop (it is shutting down or restarting). Polls without waiting. */
bool service_stopping(void);

#endif
