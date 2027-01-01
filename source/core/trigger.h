/** @file trigger.h
 *  When the background service opens the context menu: a press of Y on its own, while HOME has
 *  the screen to itself. Pure logic, so it is tested on the host; the service feeds it the keys.
 */
#ifndef CTX_TRIGGER_H
#define CTX_TRIGGER_H

#include <stdbool.h>
#include <stdint.h>

#define KEY_BIT_Y (1u << 11) /* libctru KEY_Y */

#define TRIGGER_COOLDOWN_MS 4000 /* the app takes a moment to come up; ignore presses meanwhile */

typedef struct {
    uint32_t prev;
    int64_t last_ms;
    bool fired_before;
} Trigger;

/** Feed one scan of the pad.
 *
 *  @param held  Keys held now.
 *  @param idle  True when no game or app is loaded, so HOME is what the user looks at.
 *  @return true once per press of Y (no other key held) when @p idle and the cooldown is over.
 */
bool trigger_step(Trigger *t, uint32_t held, bool idle, int64_t now_ms);

/** The buttons held, from the raw word of the HID pad register (0x1EC46000): the register reads 0 for a
 *  pressed key, and bits 0..11 are A, B, Select, Start, Right, Left, Up, Down, R, L, X, Y. */
uint32_t pad_from_io(uint32_t raw);

/** True when the memory used by the application region says no application is loaded. */
bool trigger_idle(uint32_t app_region_used, uint32_t limit);

/** The service writes its clock to a status file every minute. A reading newer than this, not from
 *  the future and written since this boot, means the service is running. Times are Unix milliseconds;
 *  the file outlives a reboot, so @p uptime_ms (time since boot) rules out a reading of the last boot. */
#define HEARTBEAT_MAX_MS (150 * 1000LL)
bool heartbeat_fresh(int64_t heartbeat_ms, int64_t now_ms, int64_t uptime_ms);

#endif
