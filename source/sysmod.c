#include "sysmod.h"

#include <3ds.h>
#include <stdio.h>
#include <string.h>

#include "core/title.h"
#include "core/trigger.h"

#define UNIX_EPOCH_MS 2208988800000LL /* osGetTime counts from 1900 */

bool daemon_alive(void)
{
    FILE *f = fopen(DAEMON_STATUS_PATH, "r");
    if (!f) return false;
    long long hb = 0;
    char line[64];
    while (fgets(line, sizeof line, f))
        if (sscanf(line, "hb=%lld", &hb) == 1) break;
    fclose(f);
    int64_t uptime_ms = (int64_t)(svcGetSystemTick() / (SYSCLOCK_ARM11 / 1000));
    return heartbeat_fresh(hb, (int64_t)osGetTime() - UNIX_EPOCH_MS, uptime_ms);
}

/* Luma3DS SVC 0xB0: op 0 hands back a copy of the client session of a service. */
static Result control_service(u32 op, Handle *out, const char *name)
{
    register u32 r0 __asm__("r0") = op;
    register Handle *r1 __asm__("r1") = out;
    register const char *r2 __asm__("r2") = name;
    __asm__ volatile("svc 0xB0" : "+r"(r0), "+r"(r1), "+r"(r2) : : "r3", "r12", "memory", "cc");
    return (Result)r0;
}

/* PM:app LaunchTitle on a session taken over from the system: pm:app allows so few sessions that a
 * plain pmAppInit fails. Same way Plug-n-play starts its module. */
static Result launch_by_pm(uint64_t tid)
{
    Handle pm = 0;
    Result rc = control_service(0, &pm, "pm:app");
    if (R_FAILED(rc)) return rc;
    FS_ProgramInfo info = {.programId = tid, .mediaType = MEDIATYPE_NAND};
    u32 *cmd = getThreadCommandBuffer();
    cmd[0] = IPC_MakeHeader(0x1, 5, 0);
    memcpy(&cmd[1], &info, sizeof info);
    cmd[5] = PMLAUNCHFLAG_LOAD_DEPENDENCIES;
    rc = svcSendSyncRequest(pm);
    if (R_SUCCEEDED(rc)) rc = (Result)cmd[1];
    svcCloseHandle(pm);
    return rc;
}

uint32_t sysmodule_launch(uint64_t tid)
{
    Result r = nsInit();
    if (R_SUCCEEDED(r)) {
        u32 pid = 0;
        r = NS_LaunchTitle(tid, 0, &pid);
        nsExit();
    }
    if (R_FAILED(r)) r = launch_by_pm(tid); /* the system may refuse ns:s to an application */
    return (uint32_t)r;
}

DaemonState daemon_start(uint32_t *rc)
{
    FILE *f = fopen(DAEMON_CXI, "rb");
    if (!f) return DAEMON_NOT_INSTALLED;
    fclose(f);
    if (daemon_alive()) return DAEMON_RUNNING;
    uint32_t r = sysmodule_launch(CTX_DAEMON_TID);
    if (r) {
        *rc = r;
        return DAEMON_FAILED;
    }
    return DAEMON_LAUNCHED;
}
