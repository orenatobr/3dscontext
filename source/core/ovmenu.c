#include "ovmenu.h"

#include <stdio.h>
#include <string.h>

#define BG 0x0F172A
#define CARD 0x1B2336
#define ACCENT 0x22C55E
#define FG 0xF8FAFC
#define MUTED 0x94A3B8
#define DANGER 0xEF4444
#define WARN 0xF59E0B
#define ROW_H 16
#define LIST_Y 28
#define CHARS 38 /* characters that fit across the panel with a margin */

static void copy(char *dst, size_t cap, const char *src)
{
    snprintf(dst, cap, "%s", src ? src : "");
}

static void clamp_list(int *sel, int *scroll, int n)
{
    if (*sel >= n) *sel = n - 1;
    if (*sel < 0) *sel = 0;
    if (*sel < *scroll) *scroll = *sel;
    if (*sel >= *scroll + OM_PAGE) *scroll = *sel - OM_PAGE + 1;
    if (*scroll < 0) *scroll = 0;
}

void ovmenu_init(OvMenu *m, OmItem *items, size_t nitems, OmFolder *folders, size_t nfolders, int level, const char *level_name)
{
    memset(m, 0, sizeof *m);
    m->screen = OMS_LIST;
    m->items = items;
    m->nitems = nitems;
    m->folders = folders;
    m->nfolders = nfolders;
    m->level = level;
    copy(m->level_name, sizeof m->level_name, level_name);
}

void ovmenu_set_items(OvMenu *m, OmItem *items, size_t nitems, int level, const char *level_name)
{
    bool same = level == m->level;
    m->items = items;
    m->nitems = nitems;
    m->level = level;
    copy(m->level_name, sizeof m->level_name, level_name);
    if (!same) m->sel = m->scroll = 0;
    m->screen = OMS_LIST;
    clamp_list(&m->sel, &m->scroll, (int)nitems);
}

void ovmenu_message(OvMenu *m, const char *text, bool restart)
{
    copy(m->msg, sizeof m->msg, text);
    m->msg_restart = restart;
    m->screen = OMS_MESSAGE;
}

void ovmenu_details(OvMenu *m, const OmDetails *d)
{
    m->det = *d;
    if (!d->removable) {
        ovmenu_message(m, d->note[0] ? d->note : "This title cannot be removed here.", false);
        return;
    }
    m->opt_ticket = d->tickets_default;
    m->opt_rom = false;
    m->screen = OMS_CONFIRM;
}

static void open_context(OvMenu *m)
{
    const OmItem *it = &m->items[m->sel];
    copy(m->title, sizeof m->title, it->label);
    m->tid = it->tid;
    m->ctx_focus = 0;
    m->screen = OMS_CONTEXT;
}

static void open_pick(OvMenu *m)
{
    m->npick = 0;
    if (m->level >= 0) m->pick[m->npick++] = -1;
    for (size_t i = 0; i < m->nfolders; i++)
        if (m->folders[i].idx != m->level && m->npick < sizeof m->pick / sizeof *m->pick) m->pick[m->npick++] = m->folders[i].idx;
    if (!m->npick) {
        ovmenu_message(m, "There is no folder yet. Make one in HOME first (hold a title and choose a folder), then come back.", false);
        return;
    }
    m->pick_focus = m->pick_scroll = 0;
    m->screen = OMS_PICK;
}

static const OmFolder *folder_by_idx(const OvMenu *m, int idx)
{
    for (size_t i = 0; i < m->nfolders; i++)
        if (m->folders[i].idx == idx) return &m->folders[i];
    return NULL;
}

static OmAction act(OmActionKind k) { return (OmAction){.kind = k}; }

OmAction ovmenu_key(OvMenu *m, uint32_t k)
{
    switch (m->screen) {
    case OMS_LIST: {
        int n = (int)m->nitems;
        if (k & OMK_START) return act(OMA_CLOSE);
        if (k & OMK_DOWN) m->sel++;
        if (k & OMK_UP) m->sel--;
        if (k & OMK_R) m->sel += OM_PAGE;
        if (k & OMK_L) m->sel -= OM_PAGE;
        clamp_list(&m->sel, &m->scroll, n);
        if (k & OMK_B) return m->level >= 0 ? act(OMA_TOP) : act(OMA_CLOSE);
        if (n && (k & (OMK_A | OMK_Y))) {
            const OmItem *it = &m->items[m->sel];
            if (it->is_folder) {
                if (k & OMK_A) return (OmAction){.kind = OMA_OPEN_FOLDER, .folder = it->folder};
            } else {
                open_context(m);
            }
        }
        return act(OMA_NONE);
    }
    case OMS_CONTEXT:
        if (k & OMK_DOWN) m->ctx_focus = (m->ctx_focus + 1) % 3;
        if (k & OMK_UP) m->ctx_focus = (m->ctx_focus + 2) % 3;
        if (k & (OMK_B | OMK_Y)) m->screen = OMS_LIST;
        else if (k & OMK_A) {
            if (m->ctx_focus == 0) open_pick(m);
            else if (m->ctx_focus == 1) return (OmAction){.kind = OMA_DETAILS, .tid = m->tid};
            else m->screen = OMS_LIST;
        }
        return act(OMA_NONE);
    case OMS_PICK: {
        int n = (int)m->npick;
        if (k & OMK_DOWN) m->pick_focus = (m->pick_focus + 1) % n;
        if (k & OMK_UP) m->pick_focus = (m->pick_focus + n - 1) % n;
        if (k & OMK_R) m->pick_focus = m->pick_focus + OM_PAGE < n ? m->pick_focus + OM_PAGE : n - 1;
        if (k & OMK_L) m->pick_focus = m->pick_focus - OM_PAGE > 0 ? m->pick_focus - OM_PAGE : 0;
        clamp_list(&m->pick_focus, &m->pick_scroll, n);
        if (k & OMK_B) m->screen = OMS_CONTEXT;
        else if (k & OMK_A) return (OmAction){.kind = OMA_MOVE, .tid = m->tid, .folder = m->pick[m->pick_focus]};
        return act(OMA_NONE);
    }
    case OMS_CONFIRM:
        if (k & OMK_X) m->opt_ticket = !m->opt_ticket;
        if ((k & OMK_Y) && m->det.rom[0]) m->opt_rom = !m->opt_rom;
        if (k & OMK_B) m->screen = OMS_CONTEXT;
        else if (k & OMK_A) return (OmAction){.kind = OMA_UNINSTALL, .tid = m->tid, .ticket = m->opt_ticket, .rom = m->opt_rom && m->det.rom[0]};
        return act(OMA_NONE);
    case OMS_MESSAGE:
        if (k & (OMK_A | OMK_B)) {
            /* A restart message has no "later": HOME would write its old layout back over the change. */
            if (m->msg_restart) return act(OMA_RESTART);
            m->screen = OMS_LIST;
        }
        return act(OMA_NONE);
    }
    return act(OMA_NONE);
}

/* ---- drawing ------------------------------------------------------------------------------ */

static void text_fit(const Fb *fb, int x, int y, const char *s, int max, uint32_t color)
{
    char buf[OM_LABEL * 3];
    size_t n = strlen(s);
    if ((int)n > max && max > 2) {
        snprintf(buf, sizeof buf, "%.*s..", max - 2, s);
        s = buf;
    }
    fb_text(fb, x, y, s, color);
}

/* Words wrapped at @p width characters; returns the y after the last line. */
static int text_wrap(const Fb *fb, int x, int y, const char *s, int width, uint32_t color, int max_lines)
{
    char line[64];
    size_t len = 0;
    int lines = 0;
    line[0] = '\0';
    while (*s && lines < max_lines) {
        size_t wl = strcspn(s, " ");
        if (len && len + 1 + wl > (size_t)width) {
            fb_text(fb, x, y, line, color);
            y += 12;
            lines++;
            line[0] = '\0';
            len = 0;
            continue;
        }
        if (len + wl + 2 >= sizeof line) wl = sizeof line - len - 3;
        if (len) line[len++] = ' ';
        memcpy(line + len, s, wl);
        len += wl;
        line[len] = '\0';
        s += strcspn(s, " ");
        if (*s == ' ') s++;
    }
    if (len && lines < max_lines) {
        fb_text(fb, x, y, line, color);
        y += 12;
    }
    return y;
}

static void header(const OvMenu *m, const Fb *fb, const char *right)
{
    fb_fill(fb, 0, 0, 320, 22, CARD);
    fb_fill(fb, 0, 22, 320, 1, 0x475569);
    fb_fill(fb, 8, 6, 3, 10, ACCENT);
    fb_text(fb, 16, 7, "3dscontext", FG);
    if (right) {
        int w = (int)strlen(right) * 8;
        text_fit(fb, 320 - 8 - (w > 150 ? 150 : w), 7, right, 18, MUTED);
    }
    (void)m;
}

static void footer(const Fb *fb, const char *s) { text_fit(fb, 8, 229, s, CHARS, MUTED); }

static void button(const Fb *fb, int x, int y, int w, int h, const char *label, bool focus)
{
    if (focus) fb_fill(fb, x - 2, y - 2, w + 4, h + 4, ACCENT);
    fb_fill(fb, x, y, w, h, focus ? ACCENT : 0x272F42);
    int tw = (int)strlen(label) * 8;
    fb_text(fb, x + (w - tw) / 2, y + (h - 8) / 2, label, focus ? BG : FG);
}

static void draw_rows(const OvMenu *m, const Fb *fb, int count, int scroll, int focus, void (*label)(const OvMenu *, int, char *, size_t, bool *))
{
    for (int i = 0; i < OM_PAGE && scroll + i < count; i++) {
        int k = scroll + i, y = LIST_Y + i * ROW_H;
        char text[OM_LABEL + 8];
        bool folder = false;
        label(m, k, text, sizeof text, &folder);
        if (k == focus) fb_fill(fb, 4, y - 2, 312, ROW_H - 1, ACCENT);
        text_fit(fb, 10, y + 1, text, CHARS - 1, k == focus ? BG : folder ? WARN : FG);
    }
}

static void list_label(const OvMenu *m, int k, char *out, size_t cap, bool *folder)
{
    const OmItem *it = &m->items[k];
    *folder = it->is_folder;
    snprintf(out, cap, it->is_folder ? "+ %s" : "  %s", it->label);
}

static void pick_label(const OvMenu *m, int k, char *out, size_t cap, bool *folder)
{
    int f = m->pick[k];
    const OmFolder *fo = folder_by_idx(m, f);
    *folder = true;
    if (f < 0) snprintf(out, cap, "  Top level");
    else snprintf(out, cap, "+ %s (%d)", fo ? fo->label : "?", fo ? fo->count : 0);
}

void ovmenu_draw(const OvMenu *m, const Fb *fb)
{
    char buf[96];
    fb_fill(fb, 0, 0, 320, 240, BG);
    switch (m->screen) {
    case OMS_LIST:
        header(m, fb, m->level >= 0 ? m->level_name : "HOME");
        if (!m->nitems) fb_text(fb, 100, 110, "Nothing here", MUTED);
        draw_rows(m, fb, (int)m->nitems, m->scroll, m->sel, list_label);
        snprintf(buf, sizeof buf, "%d/%d  A/Y: menu  B: %s", m->nitems ? m->sel + 1 : 0, (int)m->nitems, m->level >= 0 ? "back" : "close");
        footer(fb, buf);
        break;
    case OMS_CONTEXT:
        header(m, fb, NULL);
        text_fit(fb, 16, 38, m->title, CHARS - 2, FG);
        button(fb, 60, 80, 200, 28, "Move to folder", m->ctx_focus == 0);
        button(fb, 60, 120, 200, 28, "Uninstall", m->ctx_focus == 1);
        button(fb, 60, 160, 200, 28, "Cancel", m->ctx_focus == 2);
        footer(fb, "Up/Down: choose  A: select  B: back");
        break;
    case OMS_PICK:
        header(m, fb, NULL);
        fb_text(fb, 16, 30, "Move to which folder?", FG);
        for (int i = 0; i < OM_PAGE - 1 && m->pick_scroll + i < (int)m->npick; i++) {
            int k = m->pick_scroll + i, y = LIST_Y + 12 + i * ROW_H;
            char text[OM_LABEL + 8];
            bool folder;
            pick_label(m, k, text, sizeof text, &folder);
            if (k == m->pick_focus) fb_fill(fb, 4, y - 2, 312, ROW_H - 1, ACCENT);
            text_fit(fb, 10, y + 1, text, CHARS - 1, k == m->pick_focus ? BG : FG);
        }
        footer(fb, "A: move here  B: back");
        break;
    case OMS_CONFIRM: {
        header(m, fb, NULL);
        fb_text(fb, 16, 30, "Uninstall this title?", DANGER);
        text_fit(fb, 16, 46, m->title, CHARS - 2, FG);
        snprintf(buf, sizeof buf, "%s, on the %s", m->det.kind, m->det.media);
        text_fit(fb, 16, 62, buf, CHARS - 2, MUTED);
        if (m->det.extras) snprintf(buf, sizeof buf, "Removes the title and %d update / add-on item(s).", m->det.extras);
        else snprintf(buf, sizeof buf, "Removes the title.");
        int y = text_wrap(fb, 16, 80, buf, CHARS - 2, FG, 2);
        y = text_wrap(fb, 16, y + 2, m->det.dsiware ? "DSiWare keeps its save inside the title: it goes too." : "Save data is kept, so a reinstall picks up where you were.", CHARS - 2, m->det.dsiware ? WARN : MUTED, 2);
        if (m->det.rom[0]) text_fit(fb, 16, y + 4, m->det.rom, CHARS - 2, MUTED);
        snprintf(buf, sizeof buf, "[%c] X: also delete the ticket", m->opt_ticket ? 'x' : ' ');
        fb_text(fb, 16, 168, buf, m->opt_ticket ? WARN : FG);
        if (m->det.rom[0]) {
            snprintf(buf, sizeof buf, "[%c] Y: also delete the ROM file", m->opt_rom ? 'x' : ' ');
            fb_text(fb, 16, 184, buf, m->opt_rom ? WARN : FG);
        }
        button(fb, 16, 200, 130, 22, "A: Uninstall", false);
        button(fb, 174, 200, 130, 22, "B: Cancel", false);
        break;
    }
    case OMS_MESSAGE:
        header(m, fb, NULL);
        text_wrap(fb, 16, 40, m->msg, CHARS - 2, FG, 10);
        footer(fb, m->msg_restart ? "A or B: restart now" : "A or B: continue");
        break;
    }
}
