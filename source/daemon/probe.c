/* Diagnostic build only (make -f Makefile.daemon probe): dump the writable memory of the HOME Menu to
 * sdmc:/3ds/3dscontext/probe/<time>.bin so the cursor of HOME can be found offline. Not part of the
 * released service: it needs kernel debug rights that the service does not have otherwise.
 *
 * File: "CTXP", then per region u32 address, u32 size, the bytes. tools/probe_diff.py reads it.
 */
#include <3ds.h>
#include <stdio.h>
#include <string.h>
#include <sys/stat.h>

#include "../core/probe.h"
#include "probe.h"

#define UNIX_EPOCH_MS 2208988800000LL
#define CHUNK 0x10000

static u8 g_buf[CHUNK]; /* off the small stack */

static u32 find_home(void)
{
    s32 n = 0;
    u32 pids[0x40];
    if (R_FAILED(svcGetProcessList(&n, pids, 0x40))) return 0;
    for (s32 i = 0; i < n; i++) {
        Handle h;
        if (R_FAILED(svcOpenProcess(&h, pids[i]))) continue;
        s64 tid = 0;
        Result rc = svcGetProcessInfo(&tid, h, 0x10001); /* the title id, as Luma's process list reads it */
        svcCloseHandle(h);
        if (R_SUCCEEDED(rc) && probe_is_home((u64)tid)) return pids[i];
    }
    return 0;
}

int probe_dump_home(char *out_path, size_t cap, uint32_t *bytes)
{
    *bytes = 0;
    u32 pid = find_home();
    if (!pid) return -1;
    Handle dbg;
    Result rc = svcDebugActiveProcess(&dbg, pid);
    if (R_FAILED(rc)) return (int)(rc ? rc : -2);

    mkdir("sdmc:/3ds", 0777);
    mkdir("sdmc:/3ds/3dscontext", 0777);
    mkdir("sdmc:/3ds/3dscontext/probe", 0777);
    snprintf(out_path, cap, "sdmc:/3ds/3dscontext/probe/%lld.bin", (long long)((osGetTime() - UNIX_EPOCH_MS) / 1000));
    FILE *f = fopen(out_path, "wb");
    if (!f) { svcCloseHandle(dbg); return -3; }
    fwrite("CTXP", 1, 4, f);

    u32 addr = 0, total = 0;
    for (;;) {
        MemInfo mi;
        PageInfo pi;
        if (R_FAILED(svcQueryDebugProcessMemory(&mi, &pi, dbg, addr))) break;
        u32 next = mi.base_addr + mi.size;
        if (probe_region_wanted(mi.state, mi.perm) && total + mi.size <= PROBE_MAX_BYTES) {
            u32 head[2] = {mi.base_addr, mi.size};
            fwrite(head, 4, 2, f);
            for (u32 off = 0; off < mi.size; off += CHUNK) {
                u32 n = mi.size - off > CHUNK ? CHUNK : mi.size - off;
                if (R_FAILED(svcReadProcessMemory(g_buf, dbg, mi.base_addr + off, n))) memset(g_buf, 0, n);
                fwrite(g_buf, 1, n, f);
            }
            total += mi.size;
        }
        if (next <= addr || next >= 0x40000000u) break;
        addr = next;
    }
    fclose(f);
    svcCloseHandle(dbg);
    *bytes = total;
    return 0;
}
