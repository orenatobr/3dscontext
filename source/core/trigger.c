#include "trigger.h"

bool trigger_step(Trigger *t, uint32_t held, bool idle, int64_t now_ms)
{
    bool pressed = (held & KEY_BIT_Y) && !(t->prev & KEY_BIT_Y);
    t->prev = held;
    if (!pressed || !idle || held != KEY_BIT_Y) return false;
    if (t->fired_before && now_ms - t->last_ms < TRIGGER_COOLDOWN_MS) return false;
    t->fired_before = true;
    t->last_ms = now_ms;
    return true;
}

bool trigger_idle(uint32_t app_region_used, uint32_t limit) { return app_region_used <= limit; }

bool heartbeat_fresh(int64_t heartbeat_ms, int64_t now_ms, int64_t uptime_ms)
{
    int64_t age = now_ms - heartbeat_ms;
    if (heartbeat_ms <= 0 || age < -5000 || age > HEARTBEAT_MAX_MS) return false; /* a few seconds of clock skew are fine */
    return age <= uptime_ms + 5000; /* written before this boot: the service died with it */
}

uint32_t pad_from_io(uint32_t raw) { return (raw ^ 0xFFF) & 0xFFF; }
