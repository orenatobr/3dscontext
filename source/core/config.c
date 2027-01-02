#include "config.h"

#include <stdlib.h>
#include <string.h>

static void trim(char **s)
{
    while (**s == ' ' || **s == '\t') (*s)++;
    size_t n = strlen(*s);
    while (n && ((*s)[n - 1] == ' ' || (*s)[n - 1] == '\t' || (*s)[n - 1] == '\r')) (*s)[--n] = '\0';
}

void config_parse(DaemonConfig *c, const char *text)
{
    c->launch = LAUNCH_OVERLAY;
    c->app_mem_limit = DEFAULT_APP_MEM_LIMIT;
    c->shots = true; /* ponytail: on while the menu is being built, off once the cursor is found */
    if (!text) return;
    char line[128];
    for (const char *p = text; *p;) {
        size_t n = strcspn(p, "\n");
        if (n >= sizeof line) n = sizeof line - 1;
        memcpy(line, p, n);
        line[n] = '\0';
        p += strcspn(p, "\n");
        if (*p == '\n') p++;
        char *k = line, *eq = strchr(line, '=');
        if (!eq || line[0] == '#' || line[0] == ';') continue;
        *eq = '\0';
        char *v = eq + 1;
        trim(&k);
        trim(&v);
        if (strcmp(k, "launch") == 0) {
            if (strcmp(v, "ns") == 0) c->launch = LAUNCH_NS;
            else if (strcmp(v, "reboot") == 0) c->launch = LAUNCH_REBOOT;
            else if (strcmp(v, "overlay") == 0) c->launch = LAUNCH_OVERLAY;
            else if (strcmp(v, "panel") == 0) c->launch = LAUNCH_PANEL;
        } else if (strcmp(k, "shots") == 0) {
            if (strcmp(v, "0") == 0) c->shots = false;
            else if (strcmp(v, "1") == 0) c->shots = true;
        } else if (strcmp(k, "app_mem_limit") == 0) {
            char *end;
            unsigned long x = strtoul(v, &end, 0);
            if (end != v && !*end) c->app_mem_limit = (uint32_t)x;
        }
    }
}
