/** @file homelayout.h
 *  Read and edit the HOME Menu layout (Launcher.dat and SaveData.dat): list what HOME shows and
 *  move a title into a folder or back to the top level.
 *
 *  Offsets follow github.com/mrissaoussama/HomeMenuEditor3DS. Only title positions, folder
 *  indexes and (for a folder that empties) its name and position are written; every other byte
 *  is kept as is. See docs/FORMAT.md.
 */
#ifndef CTX_HOMELAYOUT_H
#define CTX_HOMELAYOUT_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#define HL_LAUNCHER_SIZE 9560 /* system save of the HOME Menu */
#define HL_SAVEDATA_SIZE 11680 /* extdata of the HOME Menu */
#define HL_SLOTS 360
#define HL_FOLDERS 60
#define HL_FOLDER_CAP 60 /* titles HOME lets one folder hold */
#define HL_FOLDER_NAME_BYTES 0x22
#define HL_NAME_UTF8 (HL_FOLDER_NAME_BYTES / 2 * 3 + 1)

typedef enum {
    HL_OK = 0,
    HL_BAD_SIZE,       /* a buffer is not the size of its file */
    HL_INVALID,        /* the layout (before or after the edit) breaks the rules HOME relies on */
    HL_NOT_FOUND,      /* the title is not placed in the layout */
    HL_SAME_FOLDER,    /* the title is already there */
    HL_NO_SUCH_FOLDER, /* the folder does not exist */
    HL_FOLDER_FULL,    /* the folder holds HL_FOLDER_CAP titles already */
    HL_TOP_FULL,       /* no free cell at the top level */
} HlStatus;

/** One thing HOME draws in a cell of the top level or inside a folder. */
typedef struct {
    bool is_folder;
    uint64_t tid; /* titles only */
    int folder;   /* folder index: of the folder itself, or of the folder a title is in (-1 at the top level) */
    int pos;      /* cell (top level) or slot (inside a folder) */
} HlCell;

/** A folder that exists: a name and a cell. */
typedef struct {
    int idx;
    int pos;
    int count; /* titles inside */
    char name[HL_NAME_UTF8];
} HlFolder;

/** Titles and folders of the top level, in cell order. @return entries written (at most @p cap). */
size_t hl_top(const uint8_t *launcher, const uint8_t *save, HlCell *out, size_t cap);

/** Titles inside folder @p folder, in slot order. @return entries written. */
size_t hl_in_folder(const uint8_t *launcher, const uint8_t *save, int folder, HlCell *out, size_t cap);

/** Every existing folder, in cell order. @return entries written. */
size_t hl_folders(const uint8_t *launcher, const uint8_t *save, HlFolder *out, size_t cap);

/** Folder index a title sits in (-1 at the top level), or -2 when it is not in the layout. */
int hl_folder_of(const uint8_t *launcher, const uint8_t *save, uint64_t tid);

/** True when the layout obeys the rules HOME relies on: sizes are right, every folder index is
 *  -1 or an existing folder, top level cells are used once, and each folder is packed from slot 0. */
bool hl_valid(const uint8_t *launcher, size_t launcher_len, const uint8_t *save, size_t save_len);

/** Move @p tid into folder @p folder, or to the top level when @p folder is -1.
 *
 *  Inside a folder the title goes last. At the top level it takes the first free cell (never the
 *  game card's). Titles left behind in a folder close the gap, and a folder that empties is
 *  removed, as HOME does. On any status but HL_OK both buffers are left untouched.
 */
HlStatus hl_move(uint8_t *launcher, size_t launcher_len, uint8_t *save, size_t save_len, uint64_t tid, int folder);

/** Short text for a status, for the screen. */
const char *hl_status_text(HlStatus s);

#endif
