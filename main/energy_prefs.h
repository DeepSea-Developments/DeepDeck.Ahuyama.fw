#pragma once
#include <stdbool.h>
#include <stdint.h>
#include <string.h>

// Wire layout is part of the backup format. A zero record means legacy
// defaults. In particular, black is an explicit color, not a sentinel.
typedef struct {
    uint16_t fade_ms,dim_seconds,off_seconds;
    uint8_t dim_percent,highlight,color[3],reserved[5];
} dd_energy_settings;
_Static_assert(sizeof(dd_energy_settings)==16,"Keep the energy profile layout");

static inline bool dd_energy_valid(const dd_energy_settings *v)
{
    if(!v->fade_ms)return !memcmp(v,&(dd_energy_settings){0},sizeof *v);
    return v->highlight<=1 && v->fade_ms>=100 && v->fade_ms<=3000 &&
        v->dim_percent>=1 && v->dim_percent<=90 &&
        v->dim_seconds<=3600 && v->off_seconds<=3600 &&
        (!v->off_seconds || v->dim_seconds<v->off_seconds) &&
        !memcmp(v->reserved,(uint8_t[5]){0},5);
}
static inline dd_energy_settings dd_energy_resolve(dd_energy_settings v)
{
    return v.fade_ms?v:(dd_energy_settings){
        .fade_ms=400,.dim_percent=20,.color={255,255,255}
    };
}
