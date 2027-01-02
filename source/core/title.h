/** @file title.h
 *  What a HOME icon is (game CIA, NDS forwarder, DSiWare, system title) and what uninstalling it
 *  takes. Pure logic: the console side (am, romfs) feeds it what it found.
 */
#ifndef CTX_TITLE_H
#define CTX_TITLE_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

/** Title ids of this project: the app (a CIA) and the background service (a Luma system module). */
#define CTX_APP_TID 0x000400000F7E5100ULL
#define CTX_DAEMON_TID 0x0004013000F7E502ULL

/** Values of FS_MediaType. */
#define MEDIA_NAND 0
#define MEDIA_SD 1

typedef enum {
    TK_CIA,       /* an installed game or app (eShop, virtual console, homebrew, ROM inside) */
    TK_FORWARDER, /* a tiny CIA that starts a ROM kept on the SD card (ntr-forwarder style) */
    TK_DSIWARE,   /* a DSi title kept on the NAND */
    TK_SYSTEM,    /* HOME, settings, camera, ...: not ours to remove */
    TK_SELF,      /* this project */
} TitleKind;

/** Decide the kind of a title.
 *
 *  @param product_code Product code of the installed title ("CTR-H-XXXX"), or NULL when unknown.
 *  @param rom_path     Text of the forwarder's path.txt as read, or NULL when it has none.
 */
TitleKind title_kind(uint64_t tid, const char *product_code, const char *rom_path);

const char *title_kind_name(TitleKind k);

/** True when uninstalling this kind is allowed. */
bool title_removable(TitleKind k);

/** Why a kind cannot be removed (NULL for removable kinds). */
const char *title_refusal(TitleKind k);

/** Turn the text of a forwarder's path.txt into an SD path ("sdmc:/roms/x.nds"), or return false.
 *
 *  Accepts "sd:/", "sdmc:/" or "/" prefixes. The text comes from inside a CIA, so it is never
 *  trusted as a place to delete: the file must sit in a folder under /roms, /_nds or /_gba, be a ROM
 *  by extension, and no component may be "." or "..", end in a dot or a space, or hold a "~"
 *  (FAT short names such as NINTEN~1 would otherwise reach any folder).
 */
bool rom_path_clean(const char *raw, size_t len, char *out, size_t cap);

/** One AM deletion. */
typedef struct {
    uint64_t tid;
    uint8_t media;
    bool ticket; /* delete the ticket too */
} UnStep;

#define UN_MAX_STEPS 64

typedef struct {
    UnStep steps[UN_MAX_STEPS];
    size_t n;
    size_t extras; /* updates and add-on content in steps, after the title itself */
} UnPlan;

/** Where a title is installed. @return false when it is in neither list. */
bool title_media(uint64_t tid, const uint64_t *sd, size_t nsd, const uint64_t *nand, size_t nnand, uint8_t *media);

/** Plan the removal of @p tid: the title, then its update (same low id under 0x0004000E) and its
 *  add-on content (0x0004008C, same unique id). Save data is never part of a plan.
 *
 *  @param tickets Delete the tickets as well (off for eShop purchases: the ticket is what allows a re-download).
 *  @return false when the kind is not removable or the title is not installed.
 */
bool uninstall_plan(UnPlan *p, TitleKind k, uint64_t tid, const uint64_t *sd, size_t nsd, const uint64_t *nand,
                    size_t nnand, bool tickets);

/** Default for the ticket switch: forwarders are homebrew, so their ticket goes; a game keeps it. */
bool title_tickets_default(TitleKind k);

#endif
