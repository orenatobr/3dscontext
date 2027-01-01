#include "store.h"

#include <stdbool.h>
#include <stdlib.h>
#include <string.h>

#include "homelayout.h"

/* First and last differing byte; false when the buffers are equal. */
static bool diff_span(const uint8_t *a, const uint8_t *b, size_t len, size_t *first, size_t *last)
{
    size_t lo = len, hi = 0;
    for (size_t i = 0; i < len; i++) {
        if (a[i] == b[i]) continue;
        if (i < lo) lo = i;
        hi = i;
    }
    if (lo == len) return false;
    *first = lo;
    *last = hi;
    return true;
}

/* Write the bytes that differ between two same-size files; returns 0 or the store error. */
static int write_diff(const Store *s, StoreFile f, const uint8_t *from, const uint8_t *to, size_t len, int must_commit)
{
    size_t first, last;
    if (!diff_span(from, to, len, &first, &last)) return 0;
    int rc = s->write(s->ctx, f, first, to + first, last - first + 1);
    if (rc) return rc;
    rc = s->commit(s->ctx, f);
    return must_commit ? rc : 0;
}

static int write_layout(const Store *s, const uint8_t *from_l, const uint8_t *from_s, const uint8_t *to_l, const uint8_t *to_s)
{
    int rc = write_diff(s, STORE_SAVEDATA, from_s, to_s, HL_SAVEDATA_SIZE, 0);
    if (rc) return rc;
    return write_diff(s, STORE_LAUNCHER, from_l, to_l, HL_LAUNCHER_SIZE, 1);
}

StoreStatus store_apply_layout(const Store *s, const uint8_t *cur_l, const uint8_t *cur_s, const uint8_t *to_l,
                               const uint8_t *to_s, int *err)
{
    int rc = write_layout(s, cur_l, cur_s, to_l, to_s);
    if (rc) {
        write_layout(s, to_l, to_s, cur_l, cur_s); /* best effort: put the originals back */
        if (err) *err = rc;
        return STORE_WRITE_FAILED;
    }
    uint8_t *rl = malloc(HL_LAUNCHER_SIZE), *rs = malloc(HL_SAVEDATA_SIZE);
    int bad = !rl || !rs || s->read(s->ctx, STORE_LAUNCHER, 0, rl, HL_LAUNCHER_SIZE) ||
              s->read(s->ctx, STORE_SAVEDATA, 0, rs, HL_SAVEDATA_SIZE) || memcmp(rl, to_l, HL_LAUNCHER_SIZE) ||
              memcmp(rs, to_s, HL_SAVEDATA_SIZE);
    free(rl);
    free(rs);
    if (bad) {
        write_layout(s, to_l, to_s, cur_l, cur_s);
        return STORE_VERIFY_FAILED;
    }
    return STORE_OK;
}
