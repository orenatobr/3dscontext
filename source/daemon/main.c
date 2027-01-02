/* 3dscontext service: a Luma3DS system module that watches the pad from boot to shutdown and
 * opens the context menu app when Y is pressed on HOME.
 *
 * Luma loads it from sdmc:/luma/sysmodules/0004013000F7E502.cxi when something launches that title
 * (the app and the boot launcher do; needs "Enable loading external FIRMs and modules"). No
 * screen, no APT, no hid service: it reads the pad register, checks that no application is loaded and starts the app.
 *
 * Nothing here has run on a console yet. Every decision goes to sdmc:/3ds/3dscontext/daemon.log.
 */
#include <3ds.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>

#include "../core/config.h"
#include "../core/fb.h"
#include "../core/probe.h"
#include "../core/title.h"
#include "../core/trigger.h"
#include "../sysmod.h"
#include "menu.h"
#include "service.h"
#include "overlay.h"
#ifdef CTX_PROBE
#include "probe.h"
#endif

#define SRV_NOTIFY_TERMINATE 0x100
#define PAD_REGISTER 0x1EC46000 /* the pad, in the memory mapped I/O range the exheader maps (as Plug-n-play and Rosalina read it) */
#define POLL_NS (33ULL * 1000 * 1000)
#define UNIX_EPOCH_MS 2208988800000LL
#define LOG_MAX 65536
#define HEARTBEAT_EVERY_MS 60000
#define CONFIG_EVERY_MS 30000

/* A system process has no application memory to split, so take a fixed, small heap. No linear heap: the
 * kernel refuses a linear allocation to this kind of process, and the first version of this function
 * panicked on it (Luma crash dump: svcBreak from the linear allocation, at the start of the process).
 * Nothing here needs linear memory: fs, ns and srv use their own shared blocks. */
void __system_allocateHeaps(void)
{
    extern char *fake_heap_start, *fake_heap_end;
    extern u32 __ctru_heap, __ctru_heap_size, __ctru_linear_heap, __ctru_linear_heap_size;
    u32 tmp = 0;

    __ctru_heap_size = 0x80000;
    __ctru_heap = 0x08000000;
    __ctru_linear_heap = 0;
    __ctru_linear_heap_size = 0;
    if (R_FAILED(svcControlMemory(&tmp, __ctru_heap, 0, __ctru_heap_size, MEMOP_ALLOC, MEMPERM_READ | MEMPERM_WRITE)))
        svcBreak(USERBREAK_PANIC);
    fake_heap_start = (char *)__ctru_heap;
    fake_heap_end = fake_heap_start + __ctru_heap_size;
}

void __appInit(void)
{
    srvInit();
    fsInit();
    archiveMountSdmc();
}

void __appExit(void)
{
    archiveUnmountAll();
    fsExit();
    srvExit();
}

static Handle g_notify;
static bool g_stop;

bool service_stopping(void)
{
    u32 id = 0;
    if (!g_stop && g_notify && R_SUCCEEDED(svcWaitSynchronization(g_notify, 0)) && R_SUCCEEDED(srvReceiveNotification(&id)) && id == SRV_NOTIFY_TERMINATE)
        g_stop = true;
    return g_stop;
}

static int64_t now_ms(void) { return (int64_t)osGetTime() - UNIX_EPOCH_MS; }

static void log_line(const char *fmt, ...)
{
    FILE *f = fopen(DAEMON_LOG_PATH, "a");
    if (f) fseek(f, 0, SEEK_END); /* ftell of an append stream says 0 until something is written */
    if (f && ftell(f) > LOG_MAX) { /* keep the newest part only: start over */
        fclose(f);
        f = fopen(DAEMON_LOG_PATH, "w");
    }
    if (!f) return;
    fprintf(f, "%lld ", (long long)now_ms());
    va_list ap;
    va_start(ap, fmt);
    vfprintf(f, fmt, ap);
    va_end(ap);
    fputc('\n', f);
    fclose(f);
}

static void load_config(DaemonConfig *c)
{
    char text[512] = "";
    FILE *f = fopen(DAEMON_CONFIG_PATH, "r");
    if (f) {
        size_t n = fread(text, 1, sizeof text - 1, f);
        text[n] = '\0';
        fclose(f);
    }
    config_parse(c, f ? text : NULL);
}

static void write_heartbeat(void)
{
    FILE *f = fopen(DAEMON_STATUS_PATH, "w");
    if (!f) return;
    fprintf(f, "hb=%lld\n", (long long)now_ms());
    fclose(f);
}

/* The test panel: proves the drawing on a console, does nothing else. */
static void draw_test_panel(const Overlay *ov)
{
    enum { X = 40, Y = 70, W = 240, H = 100 };
    char line[48];
    fb_fill(&ov->bottom, X, Y, W, H, 0x1B2336);
    fb_frame(&ov->bottom, X, Y, W, H, 0x22C55E);
    fb_text(&ov->bottom, X + 12, Y + 10, "3dscontext overlay test", 0xF8FAFC);
    fb_text(&ov->bottom, X + 12, Y + 26, "HOME is paused. All fine.", 0x94A3B8);
    snprintf(line, sizeof line, "bottom fmt %lu stride %lu", (unsigned long)(ov->bottom_fmt & 7), (unsigned long)ov->bottom_stride);
    fb_text(&ov->bottom, X + 12, Y + 46, line, 0x94A3B8);
    fb_text(&ov->bottom, X + 12, Y + 74, "B or Y: close", 0x22C55E);
}

/* Draw on HOME: freeze the system, save what both screens show, draw, put the pixels back, thaw. HOME stays frozen
 * while this runs, so it is bounded: the test panel gives up after 30 seconds, the menu after 90 without a key. */
static void run_overlay(bool forced, bool app_loaded, const DaemonConfig *cfg)
{
    Overlay ov;
    int rc = overlay_open(&ov);
    log_line("overlay open rc=%d forced=%d mode=%s bottom pa=%08lX fmt=%08lX stride=%lu sel=%lu | top pa=%08lX fmt=%08lX stride=%lu sel=%lu", rc, forced,
             cfg->launch == LAUNCH_PANEL ? "panel" : "menu", (unsigned long)ov.bottom_pa, (unsigned long)ov.bottom_fmt, (unsigned long)ov.bottom_stride,
             (unsigned long)ov.bottom_sel, (unsigned long)ov.top_pa, (unsigned long)ov.top_fmt, (unsigned long)ov.top_stride, (unsigned long)ov.top_sel);
    if (rc) return;
    if (cfg->shots) {
        overlay_shot(&ov, now_ms() / 1000);
        log_line("overlay screenshot saved");
    }
    if (!overlay_backup(&ov)) {
        log_line("overlay: could not save the screen, nothing drawn");
    } else if (cfg->launch == LAUNCH_PANEL) {
        draw_test_panel(&ov);
        log_line("overlay panel drawn");
        uint32_t prev = overlay_pad();
        for (int i = 0; i < 30 * 60; i++) {
            svcSleepThread(16 * 1000 * 1000LL);
            uint32_t held = overlay_pad(), pressed = held & ~prev;
            prev = held;
            if (pressed & (KEY_BIT_Y | (1u << 1))) break; /* Y or B */
        }
    } else {
        menu_session(&ov, app_loaded);
        log_line("menu closed");
    }
    for (int still = 0, i = 0; still < 6 && i < 200; i++) { /* keys still down would reach HOME the moment it wakes */
        svcSleepThread(10 * 1000 * 1000LL);
        still = overlay_pad() == 0 ? still + 1 : 0;
    }
    overlay_close(&ov);
    log_line("overlay closed");
}

/* Open the app: over HOME when configured, else (or when the system refuses) by rebooting into it. */
static Result open_app(LaunchMode mode, const DaemonConfig *cfg)
{
    if (mode == LAUNCH_OVERLAY || mode == LAUNCH_PANEL) {
        run_overlay(false, false, cfg); /* it opens on Y only when no application is loaded */
        return 0;
    }
    Result rc = nsInit();
    if (R_FAILED(rc)) return rc;
    if (mode == LAUNCH_NS) {
        u32 pid = 0;
        rc = NS_LaunchTitle(CTX_APP_TID, 0, &pid);
        log_line("launch ns rc=0x%08lX pid=%lu", (unsigned long)rc, (unsigned long)pid);
        if (R_SUCCEEDED(rc)) {
            nsExit();
            return rc;
        }
    }
    rc = NS_RebootToTitle(MEDIATYPE_SD, CTX_APP_TID, 0);
    log_line("launch reboot rc=0x%08lX", (unsigned long)rc);
    nsExit();
    return rc;
}

int main(void)
{
    mkdir("sdmc:/3ds", 0777); /* the log and the heartbeat live here; a fresh SD card has neither folder */
    mkdir("sdmc:/3ds/3dscontext", 0777);
    if (daemon_alive()) return 0; /* another copy is already running */
    log_line("service started");

    if (R_FAILED(srvEnableNotification(&g_notify))) g_notify = 0;
    if (g_notify) srvSubscribe(SRV_NOTIFY_TERMINATE);

    DaemonConfig cfg;
    load_config(&cfg);
    log_line("config launch=%s app_mem_limit=%lu, application memory in use now: %lu", cfg.launch == LAUNCH_NS ? "ns" : "reboot",
             (unsigned long)cfg.app_mem_limit, (unsigned long)osGetMemRegionUsed(MEMREGION_APPLICATION));
    Trigger trig = {0};
    uint32_t prev = 0;
    int64_t next_hb = 0, next_cfg = now_ms() + CONFIG_EVERY_MS;

    for (;;) {
        if (g_notify && R_SUCCEEDED(svcWaitSynchronization(g_notify, (s64)POLL_NS))) {
            u32 id = 0;
            if (R_SUCCEEDED(srvReceiveNotification(&id)) && id == SRV_NOTIFY_TERMINATE) g_stop = true;
        } else if (!g_notify) {
            svcSleepThread((s64)POLL_NS);
        }
        if (service_stopping()) break;

        int64_t now = now_ms();
        if (now >= next_hb) {
            write_heartbeat();
            next_hb = now + HEARTBEAT_EVERY_MS;
        }
        if (now >= next_cfg) {
            load_config(&cfg);
            next_cfg = now + CONFIG_EVERY_MS;
        }

        uint32_t held = pad_from_io(*(volatile uint32_t *)PAD_REGISTER);
        uint32_t used = osGetMemRegionUsed(MEMREGION_APPLICATION);
        bool idle = trigger_idle(used, cfg.app_mem_limit);
        if ((held & KEY_BIT_Y) && !(prev & KEY_BIT_Y)) log_line("Y pressed: held=0x%03lX app_mem=%lu idle=%d", (unsigned long)held, (unsigned long)used, idle);
#ifndef CTX_PROBE
        if (probe_chord(prev, held)) { /* L+R+Y: the overlay even when the memory rule says a game is loaded */
            log_line("chord: overlay forced, app_mem=%lu", (unsigned long)used);
            run_overlay(true, !idle, &cfg);
        }
#else
        if (probe_chord(prev, held) && idle) {
            char path[96] = "";
            uint32_t bytes = 0;
            int prc = probe_dump_home(path, sizeof path, &bytes);
            log_line("probe dump rc=0x%08lX bytes=%lu file=%s", (unsigned long)prc, (unsigned long)bytes, path);
        }
#endif
        prev = held;
        if (trigger_step(&trig, held, idle, now)) {
            log_line("opening the app");
            open_app(cfg.launch, &cfg);
        }
    }
    log_line("service stopped");
    return 0;
}
