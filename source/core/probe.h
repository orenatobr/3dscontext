/** @file probe.h
 *  The diagnostic build of the service: dump HOME's memory to the SD card so the selected icon
 *  can be found offline (issue 3). Pure decisions here, the system calls are in daemon/probe.c.
 */
#ifndef CTX_PROBE_H
#define CTX_PROBE_H

#include <stdbool.h>
#include <stdint.h>

/** True for the title id of the HOME Menu of any region. */
bool probe_is_home(uint64_t tid);

/** True when a memory region of HOME is worth dumping: readable and writable, and static or
 *  private (data and heap, not code, not I/O or shared blocks). @p state is a MemState, @p perm a MemPerm. */
bool probe_region_wanted(uint32_t state, uint32_t perm);

#define PROBE_MAX_BYTES (40u << 20) /* stop a dump here: the SD card is not the place for more */

/** The dump chord: L, R and Y pressed together, and nothing else. True on the scan it is completed. */
bool probe_chord(uint32_t prev_held, uint32_t held);

#endif
