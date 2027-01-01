/** @file probe.h
 *  Diagnostic build only: dump HOME's memory. See probe.c. */
#ifndef CTX_DAEMON_PROBE_H
#define CTX_DAEMON_PROBE_H

#include <stddef.h>
#include <stdint.h>

/** Write HOME's writable memory to a file. @return 0, -1 when HOME is not found, -3 when the file cannot be made,
 *  or the error of the debug call. @p out_path gets the file name and @p bytes the size dumped. */
int probe_dump_home(char *out_path, size_t cap, uint32_t *bytes);

#endif
