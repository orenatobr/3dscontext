/** @file config.h
 *  Settings of the background service, read from sdmc:/3ds/3dscontext/config.ini (key = value).
 */
#ifndef CTX_CONFIG_H
#define CTX_CONFIG_H

#include <stdbool.h>
#include <stdint.h>

typedef enum {
    LAUNCH_REBOOT,  /* reboot the console straight into the app: slow but certain */
    LAUNCH_NS,      /* start the app over HOME: instant, falls back to a reboot when the system refuses */
    LAUNCH_OVERLAY, /* draw the menu over HOME itself, no app */
    LAUNCH_PANEL,   /* only the test panel over HOME: proves the drawing, does nothing else */
} LaunchMode;

#define DEFAULT_APP_MEM_LIMIT (4u << 20) /* ponytail: guess; the service logs the value it sees, tune app_mem_limit from the log */

typedef struct {
    LaunchMode launch;
    uint32_t app_mem_limit; /* bytes of application memory below which no application counts as loaded */
    bool shots;             /* save both screens to sdmc:/3ds/3dscontext/shot/ whenever the overlay opens */
} DaemonConfig;

/** Defaults, then whatever @p text (the file contents) overrides. Unknown keys and bad values are ignored. */
void config_parse(DaemonConfig *c, const char *text);

#endif
