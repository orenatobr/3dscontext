/** @file ovmenu.h
 *  The context menu that the service draws on HOME: which screen is up, what each key does, and how
 *  it looks. No system calls: the service feeds it keys and the data (names, folders, what an uninstall
 *  would remove), does what the actions ask, and draws the result into the framebuffer.
 *
 *  Screens: LIST (what HOME shows, a folder at a time), CONTEXT (the menu of one title), PICK (the folder
 *  to move to), CONFIRM (what an uninstall removes), MESSAGE (an outcome or a refusal).
 */
#ifndef CTX_OVMENU_H
#define CTX_OVMENU_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "fb.h"

/* The keys, as the pad register reports them (bits 0..11). */
#define OMK_A (1u << 0)
#define OMK_B (1u << 1)
#define OMK_START (1u << 3)
#define OMK_RIGHT (1u << 4)
#define OMK_LEFT (1u << 5)
#define OMK_UP (1u << 6)
#define OMK_DOWN (1u << 7)
#define OMK_R (1u << 8)
#define OMK_L (1u << 9)
#define OMK_X (1u << 10)
#define OMK_Y (1u << 11)

#define OM_MAX_ITEMS 720
#define OM_MAX_FOLDERS 60
#define OM_LABEL 40
#define OM_PAGE 12 /* rows of a list on the screen */

typedef enum { OMS_LIST, OMS_CONTEXT, OMS_PICK, OMS_CONFIRM, OMS_MESSAGE } OmScreen;

typedef struct {
    char label[OM_LABEL];
    bool is_folder;
    uint64_t tid; /* titles */
    int folder;   /* folders: the folder's index */
} OmItem;

typedef struct {
    char label[OM_LABEL];
    int idx;
    int count;
} OmFolder;

/** What the service found out about the title an uninstall is asked for. */
typedef struct {
    bool removable;      /* false: @c note says why not */
    char kind[24];       /* "Game / app (CIA)", "Forwarder", ... */
    char media[16];      /* "SD card" or "console memory" */
    int extras;          /* updates and add-on items that go with it */
    bool dsiware;        /* its save goes too */
    bool tickets_default;
    char rom[120];       /* path of the forwarder's ROM, empty when none */
    char note[96];       /* refusal */
} OmDetails;

typedef enum {
    OMA_NONE,
    OMA_CLOSE,       /* leave the menu */
    OMA_OPEN_FOLDER, /* @c folder: show its titles; the service rebuilds the items */
    OMA_TOP,         /* back to the top level; the service rebuilds the items */
    OMA_DETAILS,     /* @c tid: find out what an uninstall would do, then call ovmenu_details */
    OMA_UNINSTALL,   /* @c tid, @c ticket, @c rom */
    OMA_MOVE,        /* @c tid to @c folder (-1 is the top level) */
    OMA_RESTART,     /* restart the console now */
} OmActionKind;

typedef struct {
    OmActionKind kind;
    uint64_t tid;
    int folder;
    bool ticket, rom;
} OmAction;

typedef struct {
    OmScreen screen;
    OmItem *items;
    size_t nitems;
    OmFolder *folders;
    size_t nfolders;
    int level; /* -1 top level, else the folder shown */
    char level_name[OM_LABEL];
    int sel, scroll;

    int ctx_focus;
    int pick[OM_MAX_FOLDERS + 1];
    size_t npick;
    int pick_focus, pick_scroll;

    OmDetails det;
    bool opt_ticket, opt_rom;
    char title[OM_LABEL]; /* the title the context, pick and confirm screens are about */
    uint64_t tid;

    char msg[160];
    bool msg_restart; /* A on the message restarts the console */
} OvMenu;

/** Start at the list. @p items and @p folders stay owned by the caller and are read by the menu. */
void ovmenu_init(OvMenu *m, OmItem *items, size_t nitems, OmFolder *folders, size_t nfolders, int level, const char *level_name);

/** The list changed (a folder was opened, a title left): keep the cursor where it makes sense. */
void ovmenu_set_items(OvMenu *m, OmItem *items, size_t nitems, int level, const char *level_name);

/** Answer to OMA_DETAILS. Shows the confirm screen, or the refusal. */
void ovmenu_details(OvMenu *m, const OmDetails *d);

/** Show an outcome; with @p restart, A on it restarts the console. */
void ovmenu_message(OvMenu *m, const char *text, bool restart);

/** One press (or several at the same instant). @return what the service has to do. */
OmAction ovmenu_key(OvMenu *m, uint32_t pressed);

/** Draw the whole screen: a panel over the bottom screen, 320 x 240. */
void ovmenu_draw(const OvMenu *m, const Fb *fb);

#endif
