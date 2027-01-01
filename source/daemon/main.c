/* 3dscontext service: a Luma3DS system module that watches the pad from boot to shutdown and
 * opens the context menu app when Y is pressed on HOME.
 *
 * Luma loads it from sdmc:/luma/sysmodules/0004013000F7E502.cxi when something launches that title
 * (the app and the boot launcher do; needs "Enable loading external FIRMs and modules"). No
 * screen, no APT: it reads the pad, checks that no application is loaded and starts the app.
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
#include "../core/title.h"
#include "../core/trigger.h"
#include "../sysmod.h"
#ifdef CTX_PROBE
#include "../core/probe.h"
#include "probe.h"
#endif

#define SRV_NOTIFY_TERMINATE 0x100
#define POLL_NS (33ULL * 1000 * 1000)
#define UNIX_EPOCH_MS 2208988800000LL
#define LOG_MAX 65536
#define HEARTBEAT_EVERY_MS 60000
#define CONFIG_EVERY_MS 30000

/* A system process has no application memory to split, so take a fixed, small heap. No linear heap: the
 * kernel refuses a linear allocation to this kind of process, and the first version of this function
 * panicked on it (Luma crash dump: svcBreak from the linear allocation, at the start of the process).
 * Nothing here needs linear memory: hid, fs, ns and srv use their own shared blocks. */
void __system_allocateHeaps(void)
{
    extern char *fake_heap_start, *fake_heap_end;
    extern u32 __ctru_heap, __ctru_heap_size, __ctru_linear_heap, __ctru_linear_heap_size;
    u32 tmp = 0;

    __ctru_heap_size = 0x40000;
    __ctru_heap = 0x08000000;
    __ctru_linear_heap = 0;
    __ctru_linear_heap_size = 0;
    if (R_FAILED(svcControlMemory(&tmp, __ctru_heap, 0, __ctru_heap_size, MEMOP_ALLOC, MEMPERM_READ | MEMPERM_WRITE)))
        svcBreak(USERBREAK_PANIC);
    fake_heap_start = (char *)__ctru_heap;
    fake_heap_end = fake_heap_start + __ctru_heap_size;
}

static bool g_hid;

void __appInit(void)
{
    srvInit();
    fsInit();
    archiveMountSdmc();
    g_hid = R_SUCCEEDED(hidInit());
}

void __appExit(void)
{
    if (g_hid) hidExit();
    archiveUnmountAll();
    fsExit();
    srvExit();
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

/* Open the app: over HOME when configured, else (or when the system refuses) by rebooting into it. */
static Result open_app(LaunchMode mode)
{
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
    log_line("service started (hid=%d)", g_hid);
    if (!g_hid) return 1;

    Handle notify = 0;
    if (R_FAILED(srvEnableNotification(&notify))) notify = 0;
    if (notify) srvSubscribe(SRV_NOTIFY_TERMINATE);

    DaemonConfig cfg;
    load_config(&cfg);
    log_line("config launch=%s app_mem_limit=%lu, application memory in use now: %lu", cfg.launch == LAUNCH_NS ? "ns" : "reboot",
             (unsigned long)cfg.app_mem_limit, (unsigned long)osGetMemRegionUsed(MEMREGION_APPLICATION));
    Trigger trig = {0};
    uint32_t prev = 0;
    int64_t next_hb = 0, next_cfg = now_ms() + CONFIG_EVERY_MS;

    for (;;) {
        if (notify && R_SUCCEEDED(svcWaitSynchronization(notify, (s64)POLL_NS))) {
            u32 id = 0;
            if (R_SUCCEEDED(srvReceiveNotification(&id)) && id == SRV_NOTIFY_TERMINATE) break;
        } else if (!notify) {
            svcSleepThread((s64)POLL_NS);
        }

        int64_t now = now_ms();
        if (now >= next_hb) {
            write_heartbeat();
            next_hb = now + HEARTBEAT_EVERY_MS;
        }
        if (now >= next_cfg) {
            load_config(&cfg);
            next_cfg = now + CONFIG_EVERY_MS;
        }

        hidScanInput();
        uint32_t held = hidKeysHeld() & 0xFFF; /* the buttons only: no touch, no circle pad */
        uint32_t used = osGetMemRegionUsed(MEMREGION_APPLICATION);
        bool idle = trigger_idle(used, cfg.app_mem_limit);
        if ((held & KEY_BIT_Y) && !(prev & KEY_BIT_Y)) log_line("Y pressed: held=0x%03lX app_mem=%lu idle=%d", (unsigned long)held, (unsigned long)used, idle);
#ifdef CTX_PROBE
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
            open_app(cfg.launch);
        }
    }
    log_line("service stopped");
    return 0;
}
