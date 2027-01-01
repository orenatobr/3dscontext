/** @file amio.h
 *  Installed titles and their removal through the AM service, plus what the uninstall screen
 *  needs to know about a title: its product code and, for a forwarder, the ROM it points to.
 */
#ifndef CTX_AMIO_H
#define CTX_AMIO_H

#include <3ds.h>
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "core/title.h"

typedef struct {
    uint64_t *sd, *nand;
    size_t nsd, nnand;
} Installed;

Result amio_init(void);
void amio_exit(void);

/** List the titles on the SD card and the NAND. Free with amio_free. */
bool amio_list(Installed *in);
void amio_free(Installed *in);

/** Product code of an installed title ("CTR-P-XXXX"), or an empty string. */
void amio_product_code(uint8_t media, uint64_t tid, char out[16]);

/** Read the forwarder path file (romfs:/path.txt) of a title. @return false when it has none. */
bool amio_rom_text(uint8_t media, uint64_t tid, char *out, size_t cap);

/** Delete one step of an uninstall plan: the title, then its ticket when asked. */
Result amio_delete(const UnStep *s);

#endif
