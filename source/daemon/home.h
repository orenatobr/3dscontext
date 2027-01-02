/** @file home.h
 *  What the menu shows: the HOME layout and the names of the titles, read from HOME's own saves. */
#ifndef CTX_DAEMON_HOME_H
#define CTX_DAEMON_HOME_H

#include <stddef.h>
#include <stdint.h>

#include "../core/smdh.h"
#include "../region.h"

typedef struct {
    uint8_t *launcher, *save; /* Launcher.dat and SaveData.dat, malloc'd */
    size_t nlauncher, nsave;
    NameDB *names; /* malloc'd */
    const Region *region;
} HomeData;

/** Read the layout and the names. The HOME saves are opened only for this call, so HOME can open them itself.
 *  @return 0, or -1 with a sentence for the screen in @p err. */
int home_load(HomeData *h, char *err, size_t cap);

void home_free(HomeData *h);

#endif
