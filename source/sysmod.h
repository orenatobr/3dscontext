/** @file sysmod.h
 *  Start the background service (source/daemon) from the app or from the boot launcher.
 */
#ifndef CTX_SYSMOD_H
#define CTX_SYSMOD_H

#include <stdbool.h>
#include <stdint.h>

#define DAEMON_CXI "sdmc:/luma/sysmodules/0004013000F7E502.cxi"
#define DAEMON_STATUS_PATH "sdmc:/3ds/3dscontext/daemon.status"
#define DAEMON_CONFIG_PATH "sdmc:/3ds/3dscontext/config.ini"
#define DAEMON_LOG_PATH "sdmc:/3ds/3dscontext/daemon.log"

/** True when the service has a fresh heartbeat on the SD card. */
bool daemon_alive(void);

typedef enum {
    DAEMON_NOT_INSTALLED, /* no .cxi in sdmc:/luma/sysmodules */
    DAEMON_RUNNING,       /* a heartbeat is already on the SD card */
    DAEMON_LAUNCHED,      /* launch accepted, the heartbeat follows within a minute */
    DAEMON_FAILED,        /* the system refused both ways of launching it */
} DaemonState;

/** Launch the service unless it is already running. @p rc gets the system's answer on DAEMON_FAILED. */
DaemonState daemon_start(uint32_t *rc);

/** Start another Luma system module by title id (its .cxi must be in sdmc:/luma/sysmodules). */
uint32_t sysmodule_launch(uint64_t tid);

#endif
