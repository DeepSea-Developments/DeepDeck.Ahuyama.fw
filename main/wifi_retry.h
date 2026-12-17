#pragma once
#include <stdbool.h>
#include <stdint.h>

// Only the Wi-Fi task owns this state. Times are monotonic milliseconds.
typedef enum { DD_JOIN, DD_LEASE, DD_ONLINE, DD_PAUSE, DD_SETUP } dd_net_phase;
typedef struct {
    dd_net_phase phase;
    unsigned failures;
    int64_t deadline;
    bool had_lease;
} dd_net;

static inline void dd_join(dd_net *s, int64_t now)
{
    s->phase=DD_JOIN;
    s->deadline=now+15000;
}
static inline void dd_associated(dd_net *s, int64_t now)
{
    if(s->phase==DD_JOIN) {
        s->phase=DD_LEASE;
        s->deadline=now+15000;
    }
}
static inline void dd_online(dd_net *s)
{
    *s=(dd_net){.phase=DD_ONLINE,.had_lease=true};
}
static inline void dd_failed(dd_net *s, int64_t now)
{
    // Ignore the disconnect callback generated when the watchdog cancels a try.
    if(s->phase==DD_PAUSE || s->phase==DD_SETUP) return;
    if(s->failures<6) ++s->failures;
    if(!s->had_lease && s->failures==6) {
        s->phase=DD_SETUP;
        return;
    }
    unsigned delay=1u<<(s->failures>5 ? 4 : s->failures-1);
    s->phase=DD_PAUSE;
    s->deadline=now+delay*1000;
}
